---
title: Input
nav_order: 5
---

# Input

Games read **actions**, not keys. An action is a name such as `jump` that you map to one or more physical inputs in `input/controls.json`. Code asks about the action, so remapping never touches gameplay code.

## controls.json

```json
{
  "actions": {
    "jump":  ["Space", "Gamepad:A"],
    "move_left":  ["A", "Left", "Gamepad:DpadLeft"],
    "fire":  "Mouse:Left",
    "quit":  ["Escape", "Gamepad:Start"]
  }
}
```

Each action is a binding string or an array of them; the action is active when any binding is active. Names are case-insensitive.

| Kind | Names |
|------|-------|
| Letters and digits | `A` to `Z`, `0` to `9` |
| Function keys | `F1` to `F12` |
| Named keys | `Space`, `Enter`, `Escape`, `Tab`, `Backspace`, `Left`, `Right`, `Up`, `Down`, `LeftShift`, `RightShift`, `LeftControl`, `RightControl`, `LeftAlt`, `RightAlt` |
| Mouse | `Mouse:Left`, `Mouse:Right`, `Mouse:Middle` |
| Gamepad | `Gamepad:A`, `B`, `X`, `Y`, `LeftBumper`, `RightBumper`, `Back`, `Start`, `DpadUp`, `DpadRight`, `DpadDown`, `DpadLeft` |

Limits: 64 actions, 8 bindings per action, 31-character action names. Unknown binding names print a warning and are skipped. Gamepad buttons use the first connected gamepad.

## Using actions

```c
void game_update(OpxiumEngine* engine, float dt, void* userData) {
    if (opx_action_pressed(&engine->input, "jump"))  { /* went down this frame */ }
    if (opx_action_down(&engine->input, "move_left")) { /* held */ }
    if (opx_action_released(&engine->input, "fire"))  { /* went up this frame */ }
}
```

The engine loads `input/controls.json` at startup and updates action state once per frame, before your update callback runs. If the file is missing the engine prints a notice and no actions are bound, so every query returns `false`.

Register your callback once after init:

```c
opxium_engine_set_update_callback(&engine, game_update, &myState);
```

## Not yet supported

Analog sticks and triggers, text input, mouse position as an action, runtime rebinding and saving a player's remapped controls. Mouse position is available to UI code through `OPXUIInput`.
