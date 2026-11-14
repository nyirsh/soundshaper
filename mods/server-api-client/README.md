# Server API Client

A core mod for other mods. It lets them post JSON to endpoints of their choosing on the server the game signs in to, through the game's own signed-in connection, and get the answer back. The server decides what each endpoint means.

## For mods

A mod that uses it lists both core mods in its `mod.json`:

```json
"dependencies": ["mod-core", "server-api-client"]
```

It ships a script at `SoundShaper/Mods/<its id>.gm`, which [Mod core](../mod-core/README.md) loads when the game starts, so it doesn't need to edit any game file:

```
SERVERAPI_OnLogin({
    execute = function() {
        SERVERAPI_Post("/scores", { best = 42 }, function(callbackData, response, errCode) {
            if (errCode == SERVERAPI_OK) {
                // response: the server's answer, as a table (or null, if the game doesn't hand it on)
            }
        }, null);
    }
});
```

[Server API Sync](../server-api-sync) is a complete example.

| Function | |
| --- | --- |
| `SERVERAPI_Post(endpoint, data, callback, callbackData)` | Posts `data` to `endpoint` (text, e.g. `"/scores"`). `data` is a table (sent as JSON), a string of JSON, or `null`. Posts wait until the game is signed in, and are sent one at a time, in order. Data too big for one post is sent in parts automatically (see [For servers](#for-servers)). `callback(callbackData, response, errCode)` is optional. Returns `false` (and never calls back) if the post is refused: no endpoint, or too many waiting (64). |
| `SERVERAPI_OnLogin(handler)` | Calls `handler.execute()` each time the game signs in. If it already has, it calls it straight away too. |
| `SERVERAPI_IsOnline()` | Whether the game is signed in. |
| `SERVERAPI_Route(endpoint)` | The route a post to `endpoint` goes to, from the server's root, e.g. `/~identity:<player>/~record:%2F~level:custom:serverInfo.post`, for logs and toasts. The endpoint is put in as it is, not URL-encoded. |
| `SERVERAPI_ErrorText(errCode)` | An `errCode` in words, e.g. for a mod's own status. |

`errCode` is `SERVERAPI_OK` (0), or one of these:

- `SERVERAPI_ERROR_TIMEOUT`: no answer within 30 s.
- `SERVERAPI_ERROR_SEND`: the game wouldn't send it.
- `SERVERAPI_ERROR_OFFLINE`: the game signed out while it was being sent. Posts still waiting are kept for the next sign-in.
- Any other non-zero value is the game's own network error, e.g. when the server has no such endpoint.

Its status in the Mods list says how it's doing: "Not signed in", or "Signed in" (with how many posts are waiting, and the last failure if there was one).

## For servers

Every post is the game's leaderboard record post (`Watermelon_Record_Post`, the one it posts level scores with), so it comes with the player's session like the game's other requests. The record id is `custom:<endpoint>`, which the game puts under `/~level:` and URL-encodes into the path:

```
POST <the game's base URL>/~identity:<player id>/~record:%2F~level:custom:<endpoint, URL-encoded>.post
```

So `SERVERAPI_Post("/modlist", ...)` arrives as `POST .../~identity:<player id>/~record:%2F~level:custom:%2Fmodlist.post`. The `custom:` prefix keeps these apart from real level ids. Check that `<player id>` is the signed-in player's, as the score route does.

The body is a form, as the game sends scores: `data=<the JSON, URL-encoded>`.

The game cuts a score's body off at about 2000 bytes, so URL-encoded JSON longer than 1800 characters (`SERVERAPI_PART_SIZE`) is sent in parts, one post each, in order, to the same route: `transfer=<id>&part=<from 0>&parts=<how many>&data=<this part of the URL-encoded JSON>`. A part never cuts through a `%XX` escape, but it can cut through a UTF-8 character, so join the parts' `data` as they came (still encoded) and decode the whole. Answer each part before the last with any success (`{}`); the answer to the last one is what the mod's callback gets. `part=0` starts a transfer over. `transfer` is unique within a game session only.

Answer with whatever JSON the endpoint should return; the mod's callback gets it as a table. The game's own score posts only look at whether they worked, so it may not hand the answer on: then the callback gets `null`, with `errCode` 0 for a success.

The engine's own `HttpManager` can't be used instead: on the retail Vita, `HttpManager.createGetRequest()` freezes the game.
