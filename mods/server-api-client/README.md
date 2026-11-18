# Server API Client

A core mod for other mods. It lets them post JSON to endpoints of their choosing on the server the game signs in to, through the game's own signed-in connection, and get the answer back. The server decides what each endpoint means.

Each time the game signs in, the client first checks whether the server supports the API by sending an `isCompatible` request. If the server confirms compatibility, the client sends a `handshake` containing the installed mod list. The handshake response provides server information and mod compatibility information.

All requests after the compatibility check use the game's cloud-save mechanism. The only leaderboard record post made by this mod is the initial `isCompatible` check.

## For mods

A mod that uses it lists both core mods in its `mod.json`:

```json
"dependencies": ["mod-core", "server-api-client"]
```

It ships a script at `SoundShaper/Mods/<its id>/Entry.gm`, which [Mod core](../mod-core/README.md) loads when the game starts, so it doesn't need to edit any game file:

```gm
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

[Server API Toast](../server-api-toast) is a complete example: it shows the connected server and the mod compatibility information returned by the handshake.

| Function                                                 |                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                         |
| -------------------------------------------------------- | ----------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| `SERVERAPI_Post(endpoint, data, callback, callbackData)` | Posts `data` to `endpoint` (text of letters, digits, `-`, `_` and `.`, e.g. `"scores"`). `data` is a table (sent as JSON), a string of JSON, or `null`, of at most 1 MB of JSON (`SERVERAPI_MAX_POST`). With no JSON in it (`null`, `{}` or `[]`), it sends `{"client":"server-api-client","version":4}` instead (`SERVERAPI_EMPTY_BODY`). The game hands on an empty answer to a post of just `{}`. Posts wait until the game is signed in and the API is available, and are sent one at a time, in order. All posts use the cloud-save mechanism. `callback(callbackData, response, errCode)` is optional. Returns `false` (and never calls back) if the post is refused: no endpoint, more than 1 MB of JSON, too many waiting (64), or the server is not available. |
| `SERVERAPI_OnLogin(handler)`                             | Calls `handler.execute()` each time the game signs in to a server that supports the API, after the handshake has answered. If it already has, it calls it straight away too.                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                            |
| `SERVERAPI_OnUnsupported(handler)`                       | Calls `handler.execute(why)` each time the game signs in to a server that does not support the API, once that's found out (`why` is text, e.g. `"network error 404"`). If it already has, it calls it straight away too.                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                |
| `SERVERAPI_IsOnline()`                                   | Whether the game is signed in.                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                          |
| `SERVERAPI_IsAvailable()`                                | Whether it is signed in and the server has passed the compatibility check.                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                              |
| `SERVERAPI_GetServer()`                                  | The full handshake response, or `null` when there is none. Server information is in its `serverInformation` member; mod compatibility information is in `unknownModIds` and `outdatedMods`.                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                             |
| `SERVERAPI_GetUnsupportedWhy()`                          | Why the server counts as not having the API, or `null` when it has it (or hasn't been checked yet).                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                     |
| `SERVERAPI_GetServerName()`                              | The server's name from `serverInformation.name`, or `"the server"` when there is none.                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                  |
| `SERVERAPI_GetOutdated()`                                | The handshake response's `outdatedMods` list, from 0. Each entry contains `id`, `modId`, `name` and `versionOnServer`.                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                  |
| `SERVERAPI_GetUnknown()`                                 | The handshake response's `unknownModIds` list, from 0: the installed mods the server doesn't have.                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                      |
| `SERVERAPI_TakesLargePosts()`                            | Legacy compatibility helper. Returns true while the API is available. All API posts now use cloud saves, regardless of size.                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                            |
| `SERVERAPI_Route(endpoint)`                              | The route a post to `endpoint` goes to, for logs and toasts.                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                            |
| `SERVERAPI_ErrorText(errCode)`                           | An `errCode` in words, e.g. for a mod's own status.                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                     |

`errCode` is `SERVERAPI_OK` (0), or one of these:

- `SERVERAPI_ERROR_UNSUPPORTED`: the server doesn't support the API (the compatibility check did not succeed). Posts waiting when that's found out fail with it; posts made after that, until the game signs in again, are refused (`SERVERAPI_Post` returns `false`).
- `SERVERAPI_ERROR_TIMEOUT`: no answer within 30 s.
- `SERVERAPI_ERROR_SEND`: the game wouldn't send it.
- `SERVERAPI_ERROR_OFFLINE`: the game signed out while it was being sent. Posts still waiting are kept for the next sign-in.
- Any other non-zero value is the game's own network error, e.g. when the server has no such endpoint.

The answer's booleans are represented as `1` and `0` when parsed into GameMonkey tables.

Don't put together text bigger than about 64 KB with `+` in a script: that overflows the game's stack and crashes it. Build big text with `STRINGSTREAM_Create`, `STRINGSTREAM_Append` and `STRINGSTREAM_GetString` (then `STRINGSTREAM_Delete`), or as a table that `SERVERAPI_Post` turns into JSON.

Its status in the Mods list says how it's doing: "Not signed in", "Checking the server", "The server doesn't have the API (why)", or "Connected to \<name>" (with how many mods have updates, how many the server doesn't have, how many posts are waiting, and the last failure if there was one). It logs each post (how big, its route, its answer or what went wrong) with `print` as well as `GameSystem.trace`, so RPCS3's `TTY.log` shows it.

## For servers

### Request transport

The client uses two game networking mechanisms:

- The initial `isCompatible` check is a leaderboard record post (`Watermelon_Record_Post`).
- Every other request, including `handshake` and all subsequent API requests, uses the cloud-save mechanism (`Watermelon_PostCloudSave`).

The cloud-save requests include the player's signed-in session. The server should identify the API requests by their `soundshaper` member, rather than treating them as ordinary cloud saves.

### Signing in

Each time the game signs in, the client first sends a small post to the `isCompatible` endpoint, with this body:

```json
{ "client": "server-api-client", "version": 4 }
```

This is the only leaderboard record post made by the client. It uses the game's record-post route, with the endpoint as the custom level identifier:

```text
POST <the game's base URL>/~identity:<player id>/~record:%2F~level:custom:isCompatible.post
```

The server must allow this compatibility check without requiring an authenticated player session. A server that supports the API should answer with a JSON object containing:

```json
{ "compatible": 1 }
```

Only a response table with `compatible` equal to `1` counts as compatible. If the request cannot be sent, times out, fails, or returns anything else, the client marks the server as unsupported and sends no further API requests during that sign-in.

Once compatibility is confirmed, the client sends exactly one `handshake` request using the cloud-save mechanism. Its data is the installed mods list: SoundShaper's `mods.json` as it is, including every field of each mod. For example:

```json
{
  "generated_by": "SoundShaper 1.41",
  "mods": [
    { "id": "mod-core", "name": "Mod Core", "version": 3 },
    { "id": "toast", "version": 1 }
  ]
}
```

The server should retain the list for the player's session and answer the handshake with server information and mod compatibility information:

```json
{
  "serverInformation": {
    "name": "Sound Shapes",
    "description": "This is a custom server",
    "sourceUrl": "https://gitlab.com/soundshaper/soundshapesserver.git",
    "websiteUrl": "http://127.0.0.1:8080",
    "gameUrl": ""
  },
  "unknownModIds": ["api-test"],
  "outdatedMods": [
    {
      "id": "<the server's id for it>",
      "modId": "mod-core",
      "name": "Mod core",
      "versionOnServer": 4
    }
  ]
}
```

The response members mean:

- `serverInformation`: information about the server. The client uses `serverInformation.name` for the server name.
- `unknownModIds`: installed mod IDs that the server does not have.
- `outdatedMods`: installed mods for which the server has a newer version. Each entry has the server's `id`, the mod's `modId` and `name`, and the server's `versionOnServer`.

The handshake response is retained by the client and exposed through `SERVERAPI_GetServer()`. The two mod lists are exposed through `SERVERAPI_GetUnknown()` and `SERVERAPI_GetOutdated()`.

### API requests

After the handshake, every API request uses the cloud-save mechanism (`Watermelon_PostCloudSave`), regardless of the request's size.

The request is sent to:

```text
POST <the game's base URL>/~identity:<player id>/~content:progress.put
```

The body is a multipart form, as the game sends cloud saves. Its `file` field contains the request data:

```json
{
  "soundshaper": {
    "endpoint": "<endpoint>",
    "data": "<the endpoint's JSON data>"
  }
}
```

The server should identify these requests by the `soundshaper` member and dispatch them to the specified endpoint. They are API requests, not cloud saves to store as player progress.

Answer with whatever JSON the endpoint should return. The mod's callback gets the answer parsed as a GameMonkey table (or `null` if there is no answer). Booleans are represented as `1` and `0`.

There is no longer a small-post/large-post distinction, no `largePosts` capability flag, and no multipart transfer protocol for splitting API requests into multiple leaderboard posts. The server receives API requests through cloud saves after the initial compatibility check.

The engine's own `HttpManager` can't be used instead: on the retail Vita, `HttpManager.createGetRequest()` freezes the game.
