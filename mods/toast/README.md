# Toasts

A core mod for other mods. It lets them show short messages in the top left corner of the screen, in the style of the game's own "You have been signed out of PSN" toast: a white rounded box with brown text and a shadow, fading in and out.

The game's toast is drawn at the camera's position in the world, and only appears when PSN signs you out. These toasts are drawn on the screen itself, so they show up in the same place in menus, in levels and in the editor, on every platform.

A mod that uses it lists it in its `mod.json`:

```json
"dependencies": ["toast"]
```

## Functions

| Function | |
| --- | --- |
| `TOAST_Show(text, ms)` | Queues a toast with that text. `ms` is how long it is shown, and can be left out (4000, as long as the game's own toast; at least 1000). Returns `false` if it is refused: no text, or too many waiting (16). |
| `TOAST_ShowTitled(title, text, ms, options)` | The same, with a bold title above the text. Either one can be `null`, but not both. `options` is optional (see below). |
| `TOAST_ShowLive(title, text)` | Queues a live toast: it stays until `TOAST_EndLive`, and its title and text can change while it shows (a count, a timer). Returns the toast, to pass to the two below, or `null` when it is refused. |
| `TOAST_SetLive(toast, title, text)` | Changes a live toast's title and text. Its box is sized again, but never smaller, so it doesn't jitter. |
| `TOAST_EndLive(toast)` | Lets a live toast fade out. |
| `TOAST_Clear()` | Removes the toast on screen and the ones waiting. |
| `TOAST_IsShowing()` | Whether a toast is on screen. |

Toasts are shown one at a time, in the order they were queued. Long text wraps onto more lines.

```
TOAST_Show("Connected to the server");
TOAST_Show("Level saved", 2000);
TOAST_ShowTitled("Server", "Connected to sound.example.com");
```

Toasts queued while the game is starting up wait until the main menu (or a level) is up, so they don't show over the black startup screens. A toast's time starts once it is first drawn.

### Options

`options` is a table with any of:

| Field | |
| --- | --- |
| `fadeIn = false` | Starts fully visible instead of fading in. It still fades out. |
| `onShown()` | Called, as `options.onShown()`, once the toast's first frame has been on screen. |

Together they let a toast be up during something that freezes the game, like restarting a level: show the toast, and do the slow thing in `onShown`. The game shows its last frame while it is frozen, so the toast stays on screen. [Quick restart](../quick-restart) does this.

The functions can be called once the game's scripts have loaded, e.g. from a mod's own script, which [Mod core](../mod-core/README.md) loads.
