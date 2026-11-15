# Server API Client

A core mod for other mods. It lets them post JSON to endpoints of their choosing on the server the game signs in to, through the game's own signed-in connection, and get the answer back. The server decides what each endpoint means.

Each time the game signs in, before anything else is sent, it checks that the server has the API, by asking for its [`serverInfo`](#signing-in), and then tells it which mods are installed. (This used to be the Server API Sync mod, which is part of this one now.)

## For mods

A mod that uses it lists both core mods in its `mod.json`:

```json
"dependencies": ["mod-core", "server-api-client"]
```

It ships a script at `SoundShaper/Mods/<its id>.gm`, which [Mod core](../mod-core/README.md) loads when the game starts, so it doesn't need to edit any game file:

```
SERVERAPI_OnLogin({
    execute = function() {
        SERVERAPI_Post("scores", { best = 42 }, function(callbackData, response, errCode) {
            if (errCode == SERVERAPI_OK) {
                // response: the server's answer, as a table (or null, if there is none)
            }
        }, null);
    }
});
```

[Server API Toast](../server-api-toast) is a complete example: it shows what serverInfo and the mod list found.

| Function | |
| --- | --- |
| `SERVERAPI_Post(endpoint, data, callback, callbackData)` | Posts `data` to `endpoint` (text of letters, digits, `-`, `_` and `.`, e.g. `"scores"`). `data` is a table (sent as JSON), a string of JSON, or `null`, of at most 1 MB of JSON (`SERVERAPI_MAX_POST`; see [Big posts](#big-posts)). With no JSON in it (`null`, `{}` or `[]`), it sends `{"client":"server-api-client","version":4}` instead (`SERVERAPI_EMPTY_BODY`): the game hands on an empty answer to a post of just `{}`. Posts wait until the game is signed in, and are sent one at a time, in order. `callback(callbackData, response, errCode)` is optional. Returns `false` (and never calls back) if the post is refused: no endpoint, more than 1 MB of JSON, too many waiting (64), or a server without the API. |
| `SERVERAPI_OnLogin(handler)` | Calls `handler.execute()` each time the game signs in to a server that has the API, once it has answered `serverInfo` and the mod list. If it already has, it calls it straight away too. |
| `SERVERAPI_OnUnsupported(handler)` | Calls `handler.execute(why)` each time the game signs in to a server that doesn't have the API, once that's found out (`why` is text, e.g. `"network error 404"`). If it already has, it calls it straight away too. |
| `SERVERAPI_IsOnline()` | Whether the game is signed in. |
| `SERVERAPI_IsAvailable()` | Whether it is, and the server has the API (it answered `serverInfo`). |
| `SERVERAPI_GetServer()` | `serverInfo`'s answer (`name`, `description`, `sourceUrl`, `websiteUrl`, `gameUrl`, `largePosts`), or `null` when there is none. |
| `SERVERAPI_GetUnsupportedWhy()` | Why the server counts as not having the API, or `null` when it has it (or hasn't been checked yet). |
| `SERVERAPI_GetServerName()` | Its name, or `"the server"` when there is none. |
| `SERVERAPI_GetOutdated()` | The mod list's `outdatedMods` (`id`, `modId`, `name`, `versionOnServer`), from 0: the installed mods the server has newer versions of. |
| `SERVERAPI_GetUnknown()` | The mod list's `unknownModIds`, from 0: the installed mods the server doesn't have. |
| `SERVERAPI_TakesLargePosts()` | Whether the server takes big posts as cloud saves (it says so in `serverInfo`). |
| `SERVERAPI_Route(endpoint)` | The route a small post to `endpoint` goes to, from the server's root, e.g. `/~identity:<player>/~record:%2F~level:custom:serverInfo.post`, for logs and toasts. |
| `SERVERAPI_ErrorText(errCode)` | An `errCode` in words, e.g. for a mod's own status. |

`errCode` is `SERVERAPI_OK` (0), or one of these:

- `SERVERAPI_ERROR_UNSUPPORTED`: the server doesn't have the API (it didn't answer `serverInfo`). Posts waiting when that's found out fail with it; posts made after that, until the game signs in again, are refused (`SERVERAPI_Post` returns `false`).
- `SERVERAPI_ERROR_TIMEOUT`: no answer within 30 s.
- `SERVERAPI_ERROR_SEND`: the game wouldn't send it.
- `SERVERAPI_ERROR_OFFLINE`: the game signed out while it was being sent. Posts still waiting are kept for the next sign-in.
- Any other non-zero value is the game's own network error, e.g. when the server has no such endpoint.

The answer's booleans: a small post's answer comes without them (the game drops them), and a big post's has them as `1` and `0`. Servers should answer with numbers instead.

Don't put together text bigger than about 64 KB with `+` in a script: that overflows the game's stack and crashes it. Build big text with `STRINGSTREAM_Create`, `STRINGSTREAM_Append` and `STRINGSTREAM_GetString` (then `STRINGSTREAM_Delete`), or as a table that `SERVERAPI_Post` turns into JSON.

Its status in the Mods list says how it's doing: "Not signed in", "Checking the server", "The server doesn't have the API (why)", or "Connected to <name>" (with how many mods have updates, how many the server doesn't have, how many posts are waiting, and the last failure if there was one). It logs each post (how big, which way it went, its parts, its answer or what went wrong) with `print` as well as `GameSystem.trace`, so RPCS3's `TTY.log` shows it.

### Big posts

The game's score post, which posts go as, cuts its body off at about 2000 bytes. So a post of 1000 bytes of JSON or more (`SERVERAPI_LARGE_FROM`) goes as the game's cloud save instead, which carries it in one post and hands the whole answer back.

A post is at most 1 MB of JSON (`SERVERAPI_MAX_POST`, 1048576 bytes); `SERVERAPI_Post` refuses a bigger one. 1 MB went through whole, in about 150 ms to a server on the same machine. 2 MB reached the server whole too, but the game ran out of heap before it could hand the answer on: while a post is out it's in memory several times over (the mod's data, its JSON, the cloud save it's wrapped in, and the game's own copy), and the callback got no answer. Send more than 1 MB as several posts. That's only done when the server says it takes them, in `serverInfo`: any other server would keep the post as the player's cloud save. To a server that doesn't, a big post goes as several score posts, in parts, which works with any server that has the API, a round trip per 1800 characters.

## For servers

### Small posts

A small post is the game's leaderboard record post (`Watermelon_Record_Post`, the one it posts level scores with), so it comes with the player's session like the game's other requests. The record id is `custom:<endpoint>`, which the game puts under `/~level:`:

```
POST <the game's base URL>/~identity:<player id>/~record:%2F~level:custom:<endpoint>.post
```

So `SERVERAPI_Post("modlist", ...)` arrives as `POST .../~identity:<player id>/~record:%2F~level:custom:modlist.post`. The `custom:` prefix keeps these apart from real level ids. Check that `<player id>` is the signed-in player's, as the score route does.

The body is a form, as the game sends scores: `data=<the JSON, URL-encoded>`. Only what a form gives a meaning to (`%`, `&`, `+`, `=`, `#`), spaces, control characters and non-ASCII bytes are escaped; JSON's quotes, brackets and other punctuation come as they are, so decode it with a form decoder (or `Uri.UnescapeDataString`, after turning `+` into spaces), not by expecting every character escaped.

The game cuts a score's body off at about 2000 bytes, so URL-encoded JSON longer than 1800 characters (`SERVERAPI_PART_SIZE`) is sent in parts, one post each, in order, to the same route: `transfer=<id>&part=<from 0>&parts=<how many>&data=<this part of the URL-encoded JSON>`. A part never cuts through a `%XX` escape, but it can cut through a UTF-8 character, so join the parts' `data` as they came (still encoded) and decode the whole. Answer each part before the last with any success (`{}`); the answer to the last one is what the mod's callback gets. `part=0` starts a transfer over. `transfer` is unique within a game session only. (A server that takes big posts never gets these: everything long, the mod list too, comes to it as a cloud save.)

Answer with whatever JSON the endpoint should return; the mod's callback gets it as a table, without its booleans (the game drops them), so use `1` and `0`.

### Signing in

Each time the game signs in, before anything else is sent, it posts two things to the server.

First, a small post to the `serverInfo` endpoint, of just `{"client":"server-api-client","version":4}`, to check that the server has the API. It needs no session (let anyone post to it); a server with the API answers with what it is:

```json
{ "name": "...", "description": "...", "sourceUrl": "...", "websiteUrl": "...", "gameUrl": "...", "largePosts": 1 }
```

An answer without a `name` (or none, or an error, such as a server without the endpoint answering 404) means the server doesn't have the API, and nothing more goes to it until the game signs in again.

Then, to the `mods` endpoint, the installed mods: SoundShaper's `mods.json` as it is, every field of each mod. To a server that [takes big posts](#big-posts) (as `serverInfo` just said) that comes as a cloud save; to any other, as score posts [in parts](#small-posts) when it's long. Shortened here:

```json
{ "generated_by": "SoundShaper 1.41", "mods": [ { "id": "mod-core", "name": "Mod Core", "version": 3, ... }, { "id": "toast", "version": 1, ... } ] }
```

Keep the list on the session, and answer with which of those mods you don't have, and which you have newer versions of:

```json
{
  "unknownModIds": ["api-test"],
  "outdatedMods": [ { "id": "<the server's id for it>", "modId": "mod-core", "name": "Mod core", "versionOnServer": 4 } ]
}
```

Nothing else is sent until both are answered. If the mod list fails, the server still counts as having the API (it answered `serverInfo`), just with no outdated or unknown mods.

### Big posts

A server that takes big posts says so in its `serverInfo`: `{ ..., "largePosts": 1 }` (a number, as the answer's booleans don't reach the mod). Then posts of 1000 bytes of JSON or more come as the game's cloud save post (`Watermelon_PostCloudSave`), with the player's session too:

```
POST <the game's base URL>/~identity:<player id>/~content:progress.put
```

The body is a multipart form, as the game sends cloud saves, whose `file` field is the post, as it was put together, not encoded:

```json
{ "soundshaper": { "endpoint": "<endpoint>", "data": <the JSON> } }
```

Tell these apart from real cloud saves by that one `soundshaper` member, and answer them as the endpoint would answer a small post, instead of keeping them. The mod's callback gets the answer's text, parsed (with `JSON2GameMonkey`: booleans as `1` and `0`).

The engine's own `HttpManager` can't be used instead: on the retail Vita, `HttpManager.createGetRequest()` freezes the game.
