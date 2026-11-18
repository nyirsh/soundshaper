# Faster community

Makes the community screen fast. Tabs, pages, profiles and a level's info popup show in a fraction of the time, and a level you look at is downloaded before you press Play.

The game sends one request at a time, and each takes about 0.7 s over HTTPS. Scripts and drawing take a few milliseconds. So the time is almost all in how many requests the game sends, one after the other. This mod sends fewer, and sends them sooner.

## How much faster

Measured on a PS Vita with the benchmark in [Community timing](../community-timing) (SELECT + L + R on the community screen), on the same server and account, once with this mod and once without it. Each value is the average time from the action to the moment shown.

| What | Without | With | Faster |
| --- | --- | --- | --- |
| Opening a tab the first time: levels shown | 3.5 s | 0.85 s | 4× |
| … and their thumbnails | 7.7 s | 1.3 s | 6× |
| Next page | 6.7 s | 0.72 s | 9× |
| Previous page | 1.9 s | 0.71 s | 2.6× |
| Opening a tab again | 1.7 s | 0.75 s | 2.2× |
| Profile section (Favourites, Fans, Following): levels shown | 3.8 s | 0.43 s | 9× |
| … and their thumbnails | 5.4 s | 0.69 s | 8× |
| Level info popup: leaderboard | 3.9 s | 0.15 s | 26× |
| … following the author | 3.6 s | 0.15 s | 25× |
| … liked | 0.70 s | 0.15 s | 4.7× |
| More tab's banner | 1.2 s | 0.32 s | 3.8× |
| The whole benchmark | 246 s | 79 s | 3.1× |

With the mod, a level picked in the popup has also finished downloading about 1.8 s after the popup opens. Pressing Play then starts it straight away.

## What it does

Most of this needs a server that knows the mod: [soundshapesserver](https://gitlab.com/soundshaper/soundshapesserver), told about it by [Server API Client](../server-api-client). On any other server, only the changes that need no server support apply.

**Fewer requests, with a server that knows it:**
- **Thumbnails:** a page's thumbnails come as one image, an atlas, instead of one request each. So do the Online Albums icons, and the More tabs' banners together with the news image.
- **Every tab at once:** when you sign in, the first page of every tab comes in one request, so opening a tab for the first time needs none.
- **Next page:** it comes with the first, and its thumbnails are fetched ahead once everything else on the page has loaded.
- **Profiles:** opening one brings all of its sections at once.
- **Level info:** what a level's popup shows (the leaderboard and its next page, your place on it, whether you like or queued it, whether you follow its author) comes for the whole page while you look at it, in one request.
- **Albums:** each album's completion comes with the album list.
- **Offline scores:** the runs you played offline go in one request when you sign in, instead of one each.

**Sooner, and in a better order:**
- **The handshake first:** the first tab waits for Server API Client's handshake, so the server knows about the mod before it answers.
- **Nothing the old way after signing in:** whatever you open before the handshake is done (another tab, a profile, a level's info) waits for it too, instead of going out the game's way, a request per thumbnail and five per level popup. Signing in away from the community screen (in a level, say) still gets every tab's first page in one request, as soon as you're back on it.
- **No requests for missing thumbnails:** a level or album the server leaves out of a page's atlas has no image, so it isn't asked for.
- **The sign-in popup:** it stays up until the tab has its levels and thumbnails, and shows what it is waiting for if [Better login dialog](../better-login-dialog) is installed.
- **No duplicates:** a request already on its way, or answered a moment ago, isn't sent again.
- **The level, before Play:** a level whose popup has nothing else to load is downloaded while you look at it. It isn't preloaded for a leaderboard that still has pages to load, so paging through one isn't held up. Play's like status comes from the popup, so it needs no request either.
- **The like button:** it answers at once, and changes back if the server says no.
- **Unused requests:** featured levels, which the game doesn't use, are no longer asked for.
- **Online Albums, the first time after signing in:** it goes straight to the album list, instead of showing it and then switching the tab to it again (on the PS3 screen, a second slide off and on).

**Quicker on screen:**
- The slides and the More menu move by time rather than by frame, and quicker.
- Only the level panels on screen are drawn.
- A tab that is loading shows the game's loading animation instead of "No results returned".
- An album without an icon shows a plain cover instead of loading forever.

## Requirements

- **PS Vita, PS3, PS4, Vita TV, RPCS3 or OpenEgg.** The benchmark above is from a PS Vita. The PS3, PS4 and Vita TV have their own community screen, which gets the same requests saved and quicker tab and page slides, but not the PS Vita's changes to how its paging and panels draw.
- **Server API Client.** It's listed as a dependency.
- **A server that supports it,** for the request savings. On the Vita, the gain without one is much smaller.

## Works well with

- [Better login dialog](../better-login-dialog): the sign-in popup says what it is waiting for and shows a progress bar.
- [Next Album Level](../next-album-level): a Next Level button on the win screen of an album's level, with the next level preloaded.
- [Faster fades](../faster-fades): the fade to black before a level and after it takes about a third of the time.
- [News image fix](../news-image-fix): the news image shows on the Vita, and comes in the same atlas as the banners.
