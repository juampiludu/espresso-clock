# espresso-clock

Turning a 2012 Samsung Galaxy Tab 2 7.0 (GT-P3110, codename `espresso`) into an
always-on wall clock that shows the time, the weather and a photo slideshow. It
runs on [Nura](https://nura.eco) (formerly postmarketOS), a mainline Linux
distribution for phones and tablets.

> **Status:** work in progress. The custom Nura image boots with its own kernel,
> and the PowerVR SGX540 GPU works end to end (OpenGL ES 2.0 through Mesa, ~60 fps
> in kmscube). Next is the clock app, built with Qt 6 Quick.

## Goals

- Show the time and date in a large font, the current weather (Open-Meteo) and photos
  uploaded from a phone or a PC over the home network.
- Run 24/7 while plugged in, stay stable and keep the device cool.
- Have a minimal footprint: no desktop and no browser. A full-screen Qt Quick app
  draws straight to the display, accelerated by the GPU.
- Be reproducible: the whole image can be rebuilt from this repository.

## Hardware

| Component | Spec |
|-----------|------|
| SoC       | TI OMAP4430, dual Cortex-A9 @ 1 GHz (armv7) |
| RAM       | 1 GB |
| GPU       | PowerVR SGX540 (OpenGL ES 2.0, working) |
| Display   | 7" 1024x600 PLS LCD |
| Storage   | 8 GB eMMC + microSD |

## Repository layout

```
tools/       helper scripts that run on the tablet (hardware report, power logger)
image/       pmbootstrap helpers for building the custom image
packaging/   Alpine packages (APKBUILD) installed into the image:
               espresso-clock-base   WiFi fix and battery guard
               linux-espresso-clock  kernel with the SGX540 driver (CFI-safe)
               ti-sgx-um             TI's SGX userspace (fetched, unmodified)
               mesa-sgx              Mesa with the SGX Gallium shim (EGL/GBM/GLES)
               pvr-musl-compat       mmap ABI shim for the glibc blobs on musl
               espresso-clock-test   minimal DRM test client (clock + battery)
               espresso-clock        the app and its photo service
app/         the clock application, Qt 6 Quick (QML UI + C++ backends):
               src/imaging                       photo library, crop, blur, palette
               src/photos  espresso-photos       upload service and its web page
               src/system  EspressoClock.System  C++ backends (time, battery)
               src/ui      EspressoClock.Ui      design tokens and components
               src/app     EspressoClock         window, pages, entry point
               tests/      unit tests (Qt Test)
               dev/        run-host.sh and a fake sysfs to run it on a PC
```
