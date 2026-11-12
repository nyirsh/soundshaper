# Server API

A core mod for other mods: it lets them send JSON to the server the game signs in to, and get JSON back. It only works with a server that supports it (see [For servers](#for-servers)). With any other server its requests are ordinary level searches, so nothing on that server can change.

## For mods

A mod that uses it lists `"dependencies": ["mod-core", "server-api"]` in its `mod.json`. It ships a script at `SoundShaper/Mods/<its id>.gm`, which [Mod core](../mod-core/README.md) loads when the game starts. It doesn't need to edit any game file:

```
SERVERAPI_OnLogin({
    execute = function() {
        SERVERAPI_Send("my-mod", "scores", { best = 42 }, function(callbackData, response, errCode) {
            if (errCode == SERVERAPI_OK) {
                // response: whatever the server answered, as a table or a value
            }
        }, null);
    }
});
```

| Function | |
| --- | --- |
| `SERVERAPI_Send(modId, channel, data, callback, callbackData)` | Sends `data` on that channel. `data` is a table (sent as JSON), a string of JSON, or `null`. The message is queued until the server is ready, and messages are sent one at a time, in order. Large data is split into chunks automatically. `callback(callbackData, response, errCode)` is optional. Returns `false` (and never calls back) if the message is refused: a missing mod id or channel, too many waiting (64), or a server without the API. |
| `SERVERAPI_OnLogin(handler)` | Calls `handler.execute()` each time the game signs in to a server with the API. If it already has, it calls it straight away. |
| `SERVERAPI_IsAvailable()` | Signed in to a server with the API. |
| `SERVERAPI_IsOnline()` | Signed in at all. |
| `SERVERAPI_ErrorText(errCode)` | An `errCode` in words, e.g. for a mod's own status. |

`errCode` is `SERVERAPI_OK` (0), or one of these:
- `SERVERAPI_ERROR_UNSUPPORTED`: the server doesn't have the API.
- `SERVERAPI_ERROR_SERVER`: the server answered but said it failed. `response` is its `error`, if it gave one.
- `SERVERAPI_ERROR_TIMEOUT`: no answer within 30 s.
- `SERVERAPI_ERROR_SEND`: the game wouldn't send the request.
- `SERVERAPI_ERROR_OFFLINE`: the game signed out while it was being sent.
- Any other non-zero value is the game's own network error.

Its status in the Mods list says how it's doing: "Not signed in", "Signed in, checking the server...", "Connected" (with how many messages are waiting, and the last failure if there was one), or why it's off for this server, e.g. "This server does not support it".

The game notices every sign-in: the automatic one at startup, the sign-in popup, and reconnecting after an error. Messages sent while signed out wait for the next sign-in.

## For servers

Every request is the game's level search (the same endpoint and session the Community screen uses), with these extra query parameters, all URL-encoded:

| Parameter | |
| --- | --- |
| `soundshaper` | Always `1`: this is an API request, not a search. |
| `v` | The protocol version, `1`. |
| `mod`, `channel` | Which mod sent it, and what about. The mod decides the channel names. |
| `data` | The JSON (or, for a chunked message, this part of it). |
| `transfer`, `part`, `parts` | Only for a chunked message: an id for the message (unique for that player), this chunk's number from 0, and how many chunks there are. Join the `data` of parts 0 to `parts - 1` in order, as bytes, then parse it. A chunk can end in the middle of a UTF-8 character. |

Answer with the usual search response, plus a `soundshaper` object:

```json
{ "items": [], "count": 0, "nextToken": 0, "previousToken": 0,
  "soundshaper": { "ok": true, "response": { "anything": "you like" } } }
```

- **`ok`:** `true` if the request worked. For a chunk that isn't the last one, just `{ "ok": true }`. For a failure, `{ "ok": false, "error": "why" }`.
- **`response`:** what the mod's callback gets. It's only read from the answer to the last (or only) part.
- **The `hello` request:** right after each sign-in the game sends `mod=server-api&channel=hello` with no data. Answer `{ "ok": true }` to say the server has the API. Until then nothing else is sent, and any other answer turns the API off until the next sign-in.

Data travels in the URL, about 1000 characters of JSON per request (`SERVERAPI_CHUNK_SIZE`). That's fine for large JSON, but each chunk is a round trip: 100 KB is about 100 requests.
