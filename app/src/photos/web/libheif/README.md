# libheif 1.23.7, compiled to WebAssembly

Decodes HEIC photos in browsers that cannot (all but Safari). Unmodified files
from the npm package `libheif-js` 1.23.7 (`libheif-wasm/`), which holds
[libheif](https://github.com/strukturag/libheif) and
[libde265](https://github.com/strukturag/libde265).

License: LGPL-3.0, see `LICENSE`. The rest of this repository is MIT and only
loads it at run time (`../heic.js`), so it can be replaced by another build. The
source and the build scripts are at
<https://github.com/catdad-experiments/libheif-js>.

To update: replace the files and the version in the `/libheif-<version>/`
addresses (`../heic.js` and `photoservice.cpp`), which browsers keep for good.
