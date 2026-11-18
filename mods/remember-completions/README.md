# Remember completions

The game makes you play a level you made through to its end before you can publish it, and forgets that you did as soon as you leave the level. This mod remembers it, in the list of your levels (`myLevels/toc.json`): its best run, as the score the game's leaderboards use (the notes and the time, packed into one number) as `completed` on the level's entry, and the deaths as `completedDeaths`.

- A completed level has the checkmark in the top right corner of its picture on the editor menu, as a completed community level does.
- **Publish** (or **Update**) on a completed level's page asks to publish it, and does, without playing it again. Signing in first if the game is offline, as the win screen's Publish does.
- **Renaming** a level (from the editor menu or inside the editor) keeps it completed. **Changing what's in it** doesn't: after saving an edit, it has to be completed again. Copying a completed level gives a completed copy, as it is the same level.

## What counts

- Winning a level of yours from the editor menu's play, or from the editor's playtest, completes it. Not with a cheat (noclip), as the game doesn't let those publish.
- A level won in the editor's playtest with edits you haven't saved yet is completed once you save it, as long as you don't edit it again after winning.
- What the editor counts as an edit is each thing it can undo, and the tempo and the transposition. A level saved without any of these (a rename, or Save with nothing changed) stays as it was.
- Levels you completed before installing the mod aren't known to be: play each of them once.

The mod's script is loaded by [Mod core](../mod-core). It changes the win screen, the saving of your levels, the editor, the editor menu and a level's page.
