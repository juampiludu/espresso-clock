# espresso-clock

Turning a 2012 Samsung Galaxy Tab 2 7.0 (GT-P3110, codename `espresso`) into an
always-on wall clock that shows the time, the weather and a photo slideshow. It
runs on [Nura](https://nura.eco) (formerly postmarketOS), a mainline Linux
distribution for phones and tablets.

> **Status:** work in progress — building a custom minimal Nura image.

## Goals

- Show the time and date in a large font, the current weather (Open-Meteo) and photos
  synced from a home server.
- Run 24/7 while plugged in, stay stable and keep the device cool.
- Have a minimal footprint: no desktop, no browser, no GPU dependency.
- Be reproducible: the whole image can be rebuilt from this repository.

## Hardware

| Component | Spec |
|-----------|------|
| SoC       | TI OMAP4430, dual Cortex-A9 @ 1 GHz (armv7) |
| RAM       | 1 GB |
| GPU       | PowerVR SGX540 (not used) |
| Display   | 7" 1024x600 PLS LCD |
| Storage   | 8 GB eMMC + microSD |

## Repository layout

```
tools/       helper scripts that run on the tablet (hardware report, power logger)
image/       pmbootstrap helpers for building the custom image
packaging/   Alpine packages (APKBUILD) installed into the image
app/         the clock application                                 (planned)
server/      data and photo preprocessing on the home server       (planned)
```
