#include "global_hotkeys.h"

#include <QStringList>
#include <set>

namespace {
int parsePrimaryKeyToken(const QString& token, QString* normalizedToken, QString* errorMessage) {
    const QString upperToken = token.trimmed().toUpper();
    if (upperToken.size() == 1 && ((upperToken[0] >= 'A' && upperToken[0] <= 'Z') ||
                                  (upperToken[0] >= '0' && upperToken[0] <= '9'))) {
        *normalizedToken = upperToken;
        return upperToken[0].unicode();
    }

    if (upperToken.startsWith('F')) {
        bool ok = false;
        const int functionKey = upperToken.mid(1).toInt(&ok);
        if (ok && functionKey >= 1 && functionKey <= 24) {
            if (functionKey == 12) {
                *errorMessage = "Windows reserves F12 for the debugger. Choose another key.";
                return 0;
            }
            *normalizedToken = QString("F%1").arg(functionKey);
            return VK_F1 + (functionKey - 1);
        }
    }

    struct NamedKey {
        const char* token;
        int vk;
        const char* normalized;
    };

    static const NamedKey namedKeys[] = {
        {"SPACE", VK_SPACE, "Space"},
        {"TAB", VK_TAB, "Tab"},
        {"RETURN", VK_RETURN, "Return"},
        {"ENTER", VK_RETURN, "Return"},
        {"ESCAPE", VK_ESCAPE, "Escape"},
        {"ESC", VK_ESCAPE, "Escape"},
        {"BACKSPACE", VK_BACK, "Backspace"},
        {"DELETE", VK_DELETE, "Delete"},
        {"DEL", VK_DELETE, "Delete"},
        {"INSERT", VK_INSERT, "Insert"},
        {"INS", VK_INSERT, "Insert"},
        {"HOME", VK_HOME, "Home"},
        {"END", VK_END, "End"},
        {"PAGEUP", VK_PRIOR, "PageUp"},
        {"PGUP", VK_PRIOR, "PageUp"},
        {"PAGEDOWN", VK_NEXT, "PageDown"},
        {"PGDOWN", VK_NEXT, "PageDown"},
        {"LEFT", VK_LEFT, "Left"},
        {"RIGHT", VK_RIGHT, "Right"},
        {"UP", VK_UP, "Up"},
        {"DOWN", VK_DOWN, "Down"},
    };

    for (const NamedKey& namedKey : namedKeys) {
        if (upperToken == QLatin1String(namedKey.token)) {
            *normalizedToken = QLatin1String(namedKey.normalized);
            return namedKey.vk;
        }
    }

    *errorMessage = QString("Unsupported key token '%1'.").arg(token);
    return 0;
}

QString parseShortcut(const QString& text, QString& name, UINT& modifiers, UINT& key) {
    QString primary;
    const auto tokens = text.split('+');
    for (const QString& raw : tokens) {
        const QString token = raw.trimmed().toLower();
        UINT flag = 0;
        if (token == "ctrl" || token == "control") flag = MOD_CONTROL;
        else if (token == "alt") flag = MOD_ALT;
        else if (token == "shift") flag = MOD_SHIFT;
        else if (token == "win" || token == "meta") flag = MOD_WIN;
        else if (token == "lalt" || token == "leftalt" || token == "ralt" || token == "rightalt")
            return "Use Alt to accept either Alt key, or choose another shortcut.";

        if (flag) {
            if (modifiers & flag) return QString("Repeated modifier '%1'.").arg(raw);
            modifiers |= flag;
        } else {
            if (key) return "Use exactly one non-modifier key.";
            QString error;
            key = parsePrimaryKeyToken(token, &primary, &error);
            if (!key) return error;
        }
    }
    if (!key) return "Add a non-modifier key, for example Ctrl+F1.";

    QStringList parts;
    if (modifiers & MOD_CONTROL) parts << "Ctrl";
    if (modifiers & MOD_ALT) parts << "Alt";
    if (modifiers & MOD_SHIFT) parts << "Shift";
    if (modifiers & MOD_WIN) parts << "Win";
    parts << primary;
    name = parts.join('+');
    return {};
}
}

QString GlobalHotkeys::update(HWND window, const Bindings& changes) {
    auto next = active_;
    std::set<int> usedIds;
    for (const auto& [name, binding] : active_) {
        usedIds.insert(binding.id);
        if (changes.count(binding.action)) next.erase(name);
    }

    for (const auto& [action, text] : changes) {
        if (text.isEmpty()) continue;
        Registration binding{action, 0, 0, 0};
        QString name;
        const QString error = parseShortcut(text, name, binding.modifiers, binding.key);
        if (!error.isEmpty()) return QString("'%1': %2").arg(text, error);
        if (next.count(name)) return QString("'%1' is assigned to two actions. Choose distinct shortcuts.").arg(name);
        auto existing = active_.find(name);
        if (existing != active_.end()) binding.id = existing->second.id;
        next.emplace(name, binding);
    }

    // Reserve every new combination before releasing any working shortcut.
    std::set<int> added;
    for (auto& [name, binding] : next) {
        if (binding.id) continue;
        int id = 1;
        while (usedIds.count(id)) ++id;
        UINT flags = binding.modifiers;
        if (binding.action == Mute || binding.action == AdminRestart) flags |= MOD_NOREPEAT;
        if (!RegisterHotKey(window, id, flags, binding.key)) {
            const DWORD error = GetLastError();
            for (int reserved : added) UnregisterHotKey(window, reserved);
            return QString("Windows could not register '%1' (error %2). Choose an available shortcut.").arg(name).arg(error);
        }
        binding.id = id;
        usedIds.insert(id);
        added.insert(id);
    }

    for (const auto& [name, binding] : active_) {
        if (!next.count(name)) UnregisterHotKey(window, binding.id);
    }
    active_.swap(next);
    return {};
}

QString GlobalHotkeys::shortcut(Action action) const {
    for (const auto& [name, binding] : active_) {
        if (binding.action == action) return name;
    }
    return {};
}

std::optional<GlobalHotkeys::Action> GlobalHotkeys::actionForMessage(const MSG& message) const {
    if (message.message == WM_HOTKEY) {
        for (const auto& [name, binding] : active_) {
            if (message.wParam == static_cast<WPARAM>(binding.id) &&
                LOWORD(message.lParam) == binding.modifiers && HIWORD(message.lParam) == binding.key)
                return binding.action;
        }
    }
    return {};
}

void GlobalHotkeys::clear(HWND window) {
    for (const auto& [name, binding] : active_) UnregisterHotKey(window, binding.id);
    active_.clear();
}
