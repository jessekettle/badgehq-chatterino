<img src="resources/icon.png" alt="BadgeHQ Chatterino" width="128">

# BadgeHQ Chatterino

A chat client for Twitch, Kick, YouTube and TikTok that shows the badges, usercards and paints from [BadgeHQ](https://www.badgehq.xyz).

It's based on [Moltorino](https://github.com/EEVA-inc/Moltorino), and works like the Chatterino you know. It can sit next to any other version.

## Download

Get the installer from the [latest release](https://github.com/jessekettle/badgehq-chatterino/releases/latest). It's for 64-bit Windows 10 and 11.

Windows may say it protected your PC, because the installer isn't signed. Click **More info**, then **Run anyway**.

There are no automatic updates. To update, run the newer installer over the old one. Your settings stay.

Your tabs, highlights, filters, settings and login are shared with Chatterino 2, Chatterino7 and Moltorino, so it opens the way you already have it set up. Close one before you open another, or the last one you close saves over the other's changes.

## What it adds

- Badges from every source on BadgeHQ, each with its own switch
- Usercards with the person's backdrop, border, badges and painted name
- Your BadgeHQ badges and badge order in `/vanity`
- Older messages load as you scroll up
- Emotes show up in the chat box as you type
- Highlights you can turn off, duplicate, or give a whole list of users
- Filter and highlight changes apply to messages already in chat
- BadgeHQ themes, painted tab names, and tab and typing animations

## Building

Follow [BUILDING_ON_WINDOWS.md](BUILDING_ON_WINDOWS.md) for the app. `scripts/installer/build.ps1` turns a finished build into the installer, using [Velopack](https://velopack.io).

The themed backdrops aren't in this repository. A build without them shows people's colours instead.

## Credits

- [Moltorino](https://github.com/EEVA-inc/Moltorino), which this is a fork of
- [Chatterino7](https://github.com/SevenTV/chatterino7) by 7TV
- [Chatterino 2](https://github.com/Chatterino/chatterino2) and everyone who has worked on it

The code is under the [MIT licence](LICENSE). The BadgeHQ name, logo and artwork aren't part of it.
