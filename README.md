# Luce+: Dream Remote Control

A pocket-sized reality check for the **M5Stack StickS3**. Press the blue button and ask yourself: **STAI SOGNANDO?** (Are you dreaming?)

I built Luce+ as a daytime reminder to question whether I’m dreaming, a practice used in lucid dreaming. When the prompt appears, pause for a moment and ask yourself how you got where you are.

The device needs no phone, account, or internet connection. It's silent by design, including at startup.

<img src="docs/luce-plus.webp" alt="M5Stack StickS3 on a red surface, displaying STAI SOGNANDO?" width="560">

## Where the idea came from

I got the idea while reading [*The Phase* (*La Fase*)](https://remspace.net/files/the_phase.pdf#page=387) by [Michael Raduga](https://remspace.net/it/michael-raduga/). He mentions a TV remote as an example of a familiar object to imagine holding. That gave me a task of my own to try in a lucid dream: find a remote and turn up the brightness of the whole scene.

So I built the real-world version. When I’m awake, the blue button just asks **STAI SOGNANDO?** If the same remote shows up in a dream, I’d like to see what else it can do. That’s where **Luce+** comes from: *luce* is Italian for “light,” and the name is a nod to *Lucid Plus*.

Electronics can behave strangely in dreams: a screen might show garbled text, or a button might do something unexpected. Using Luce+ while awake gives me a reference for how it normally behaves. If I recognize it in a dream and it does something different, that mismatch might be my cue to stop and ask whether I’m dreaming.

## Controls

| Control | Action |
| --- | --- |
| Blue button | Show or hide the prompt. Each new view starts in white. |
| Side button, short press | Switch between white and green. |
| Side button, hold about 0.7 seconds | Cycle through four brightness levels: sunlight, normal, evening, and night. The last setting is saved. |

The prompt shuts off after one minute of inactivity. The battery indicator stays at the top right while the screen is on.

## Tested hardware

Tested on a physical **M5Stack StickS3 (ESP32-S3)**. The `esp32-s3-devkitc-1` entry in `platformio.ini` is a build profile, not a claim that the firmware was tested on a generic DevKitC board.

## Build and upload

Install [PlatformIO Core](https://docs.platformio.org/en/latest/core/installation/index.html) (or the PlatformIO extension for VS Code). Open a terminal in the folder containing `platformio.ini`.

```sh
pio run
```

Once the build succeeds, connect the StickS3 with a USB data cable and run:

```sh
pio run -t upload
```

## Change the display text

The default prompt is in Italian. Edit the two strings in `promptLines` near the top of [src/main.cpp](src/main.cpp), save as UTF-8, then rebuild and upload. No language menu or extra configuration is needed.

```cpp
// English
constexpr const char* promptLines[] = {"ARE YOU", "DREAMING?"};
// Spanish: {"¿ESTÁS", "SOÑANDO?"}
// French:  {"EST-CE QUE", "TU RÊVES ?"}
```

Keep each line short. The bundled bitmap font covers basic Latin and Latin-1 accents. See [FONT-LICENSE.txt](FONT-LICENSE.txt) for the font license.
