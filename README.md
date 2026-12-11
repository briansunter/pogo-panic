# Pogo Panic

A tiny Game Boy arcade platformer built with GBDK-2020. The player is always bouncing on a pogo stick across side-scrolling courses; steer left/right, stomp with A to break cracked blocks and rocks, use B to tilt in the air or short-hop on landing, and grab the key before reaching the exit on the right. Every 10 coins grants a bubble shield.

**Play it in your browser:** https://briansunter.github.io/pogo-panic/

![Pogo Panic running in the browser](docs/media/screenshot.png)

![Gameplay — level A01, dodging spikes and bouncing for the battery](docs/media/gameplay.png)

## Build

```sh
npm install
npm run setup:gbdk
npm run build:rom
```

The ROM is written to `dist/pogo-panic.gb` and copied to `public/roms/pogo-panic.gb` for the browser runner.

The production browser build is written to `site-dist/`, separate from the ROM artifact directory.

## Play In Browser

```sh
npm run dev
```

Open `http://127.0.0.1:5173/`.

Controls:

- Arrow Left / Arrow Right: steer
- A: stomp / break cracked blocks and rocks
- B: tilt in the air, or hold to short-hop on landing
- Enter: start / pause

## Test

```sh
npm test
npm run build
```
