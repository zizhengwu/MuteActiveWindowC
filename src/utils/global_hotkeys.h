#pragma once

#include <Windows.h>
#include <QString>
#include <map>
#include <optional>

class GlobalHotkeys {
public:
    enum Action { Mute, AdminRestart, VolumeUp, VolumeDown };
    using Bindings = std::map<Action, QString>;

    // Empty shortcuts disable the corresponding actions. Other actions keep their bindings.
    QString update(HWND window, const Bindings& changes);
    QString shortcut(Action action) const;
    std::optional<Action> actionForMessage(const MSG& message) const;
    void clear(HWND window);

private:
    struct Registration {
        Action action;
        int id;
        UINT modifiers;
        UINT key;
    };
    std::map<QString, Registration> active_;
};
