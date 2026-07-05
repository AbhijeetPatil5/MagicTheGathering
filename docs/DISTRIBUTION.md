# Distribution Guide

**See also:** [DESIGN.md](DESIGN.md) §9 and §16.

## Primary Channel

The app is distributed via **sideload** — thumbdrive, Google Drive, or direct file share — not app stores initially.

| Platform | Package | Typical size |
|----------|---------|--------------|
| Android | APK | ~4–5 GB (includes MQ card art) |
| iOS | IPA | ~4–5 GB (requires sideload tooling) |

## Updates

Replace the full APK/IPA when the card catalog, MQ art bundle, or engine changes. OTA delta updates are a future optional enhancement (see DESIGN §9.3).

## iOS Notes

- App Store and TestFlight impose much lower size limits than sideload.
- Sideload via AltStore, Xcode direct install, or enterprise distribution for friend testing.

## Attribution

Include MTGJSON and Scryfall attribution in the app About screen per their terms of use.
