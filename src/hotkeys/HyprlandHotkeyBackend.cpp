#include "hotkeys/HyprlandHotkeyBackend.h"

#include <QCoreApplication>
#include <QKeySequence>
#include <QLoggingCategory>
#include <QProcess>
#include <QStringList>
#include <QUrl>
#include <QFile>

Q_LOGGING_CATEGORY(lcHyprlandHotkey, "omniclicker.hotkey.hyprland")

namespace {

/// Converts Qt modifiers to the Hyprland modifier string format.
/// Hyprland uses: SUPER, CTRL, ALT, SHIFT (space-separated for combos).
QString toHyprlandModifiers(Qt::KeyboardModifiers modifiers)
{
    QStringList parts;
    if (modifiers & Qt::MetaModifier) {
        parts << QStringLiteral("SUPER");
    }
    if (modifiers & Qt::ControlModifier) {
        parts << QStringLiteral("CTRL");
    }
    if (modifiers & Qt::AltModifier) {
        parts << QStringLiteral("ALT");
    }
    if (modifiers & Qt::ShiftModifier) {
        parts << QStringLiteral("SHIFT");
    }
    // Hyprland uses empty string for no modifiers
    return parts.isEmpty() ? QString() : parts.join(QStringLiteral(" "));
}

/// Converts a Qt key to the Hyprland key name.
/// Hyprland uses XKB key names — single letters are lowercase,
/// special keys like F1-F12, Return, etc. use their XKB names.
QString toHyprlandKey(int key)
{
    if (key == Qt::Key_CapsLock) {
        return QStringLiteral("Caps_Lock");
    }
    if (key == Qt::Key_ScrollLock) {
        return QStringLiteral("Scroll_Lock");
    }

    QString keyName = QKeySequence(key).toString(QKeySequence::PortableText);

    // Single character keys should be lowercase for Hyprland.
    if (keyName.length() == 1) {
        return keyName.toLower();
    }

    return keyName;
}

/// Escapes a string for use inside a Lua double-quoted string literal.
QString toLuaString(QString value)
{
    value.replace(QLatin1Char('\\'), QStringLiteral("\\\\"));
    value.replace(QLatin1Char('"'), QStringLiteral("\\\""));
    return value;
}

/// Builds the key string used by the Hyprland Lua API, e.g. "SUPER + SHIFT + F8".
QString toLuaKey(const QString& modifiers, const QString& key)
{
    const QStringList parts = modifiers.split(QLatin1Char(' '), Qt::SkipEmptyParts);
    if (parts.isEmpty()) {
        return key;
    }
    return parts.join(QStringLiteral(" + ")) + QStringLiteral(" + ") + key;
}

bool runHyprctl(const QStringList& args, QString* errorOut = nullptr)
{
    QProcess proc;
    if (QFile::exists(QStringLiteral("/.flatpak-info"))) {
        QStringList flatpakArgs;
        
        // Pass the HYPRLAND_INSTANCE_SIGNATURE to the host environment, 
        // as flatpak-spawn clears it by default.
        const QByteArray sig = qgetenv("HYPRLAND_INSTANCE_SIGNATURE");
        if (!sig.isEmpty()) {
            flatpakArgs << QStringLiteral("--env=HYPRLAND_INSTANCE_SIGNATURE=") + QString::fromUtf8(sig);
        }
        
        flatpakArgs << QStringLiteral("--host") << QStringLiteral("hyprctl") << args;
        proc.start(QStringLiteral("flatpak-spawn"), flatpakArgs);
    } else {
        proc.start(QStringLiteral("hyprctl"), args);
    }
    proc.waitForFinished(5000);

    const QString out = QString::fromUtf8(proc.readAllStandardOutput()).trimmed();
    const QString err = QString::fromUtf8(proc.readAllStandardError()).trimmed();

    // hyprctl exits with code 0 even when the request was rejected (for example
    // "unknown request" when using `keyword` on a Lua config), so the reply
    // text is the only reliable success indicator.
    if (proc.exitStatus() == QProcess::NormalExit && proc.exitCode() == 0
        && out.compare(QStringLiteral("ok"), Qt::CaseInsensitive) == 0) {
        return true;
    }

    const QString message = !err.isEmpty() ? err
                            : out.isEmpty() ? QStringLiteral("hyprctl did not reply")
                                            : out;
    qCWarning(lcHyprlandHotkey) << "hyprctl failed. Args:" << args << "Reply:" << message;
    if (errorOut) {
        *errorOut = message;
    }
    return false;
}

} // namespace

HyprlandHotkeyBackend::~HyprlandHotkeyBackend()
{
    stop();
}

QString HyprlandHotkeyBackend::name() const
{
    return QStringLiteral("Hyprland IPC (hyprctl)");
}

bool HyprlandHotkeyBackend::start(const Hotkey& hotkey, Callback callback, const QString& activationId, QString* error)
{
    stop();
    if (hotkey.key >= Qt::Key_F25 && hotkey.key <= Qt::Key_F35) {
        if (error) {
            *error = QStringLiteral("F25-F35 are only supported by the X11 hotkey backend.");
        }
        return false;
    }
    callback_ = std::move(callback);

    const QString modStr = toHyprlandModifiers(hotkey.modifiers);
    const QString keyStr = toHyprlandKey(hotkey.key);

    // Inside Flatpak, the host can't execute /app/bin/omniclicker directly.
    QString exe;
    if (QFile::exists(QStringLiteral("/.flatpak-info"))) {
        exe = QStringLiteral("flatpak run io.github.omniclicker");
    } else {
        exe = QCoreApplication::applicationFilePath();
    }

    // hyprctl keyword bind "MODS, KEY, exec, COMMAND"
    // Format: modifiers, key, dispatcher, params
    const QString encodedActivationId = QString::fromLatin1(QUrl::toPercentEncoding(activationId));
    const QString command = QStringLiteral("%1 --toggle-id \"%2\"").arg(exe, encodedActivationId);
    const QString bindValue = QStringLiteral("%1, %2, exec, %3").arg(modStr, keyStr, command);

    QString hyprError;
    if (runHyprctl({ QStringLiteral("keyword"), QStringLiteral("bind"), bindValue }, &hyprError)) {
        active_ = true;
        luaBind_ = false;
        boundModifiers_ = modStr;
        boundKey_ = keyStr;
        qCInfo(lcHyprlandHotkey) << "Registered Hyprland keybinding:" << modStr << "+" << keyStr;
        return true;
    }

    // Hyprland >= 0.55 with a Lua config provider ignores `keyword bind`
    // (it replies "unknown request"). Register through the Lua API instead.
    // Keep the returned handle so stop() can unbind exactly this bind instead
    // of every bind that shares the same key.
    const QString luaKey = toLuaKey(modStr, keyStr);
    const QString luaBind =
        QStringLiteral("_omniclicker_binds = _omniclicker_binds or {}; "
                       "_omniclicker_binds[\"%1\"] = hl.bind(\"%1\", hl.dsp.exec_cmd(\"%2\"))")
            .arg(toLuaString(luaKey), toLuaString(command));
    if (!runHyprctl({ QStringLiteral("eval"), luaBind }, &hyprError)) {
        if (error) {
            *error = QStringLiteral("Failed to register Hyprland keybinding via hyprctl: %1").arg(hyprError);
        }
        return false;
    }

    active_ = true;
    luaBind_ = true;
    boundModifiers_ = modStr;
    boundKey_ = keyStr;
    qCInfo(lcHyprlandHotkey) << "Registered Hyprland keybinding:" << luaKey;
    return true;
}

void HyprlandHotkeyBackend::stop()
{
    if (!active_) {
        return;
    }

    active_ = false;

    if (!boundKey_.isEmpty()) {
        if (luaBind_) {
            const QString luaKey = toLuaKey(boundModifiers_, boundKey_);
            const QString escapedKey = toLuaString(luaKey);
            runHyprctl({ QStringLiteral("eval"),
                         QStringLiteral("if _omniclicker_binds and _omniclicker_binds[\"%1\"] then "
                                        "_omniclicker_binds[\"%1\"]:unbind(); "
                                        "_omniclicker_binds[\"%1\"] = nil end")
                             .arg(escapedKey) });
            qCInfo(lcHyprlandHotkey) << "Unregistered Hyprland keybinding:" << luaKey;
        } else {
            // hyprctl keyword unbind "MODS, KEY"
            const QString unbindValue = QStringLiteral("%1, %2").arg(boundModifiers_, boundKey_);
            runHyprctl({ QStringLiteral("keyword"), QStringLiteral("unbind"), unbindValue });
            qCInfo(lcHyprlandHotkey) << "Unregistered Hyprland keybinding:" << boundModifiers_ << "+" << boundKey_;
        }
        luaBind_ = false;
        boundModifiers_.clear();
        boundKey_.clear();
    }
}

QString HyprlandHotkeyBackend::limitation() const
{
    return QString();
}
