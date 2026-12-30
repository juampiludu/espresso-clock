// SPDX-License-Identifier: MIT
// A worker that turns HEIC photos into pixels, for browsers that cannot read
// them (all but Safari). In a worker because it takes a second or more per
// photo and the page must keep responding. It is only loaded when needed.
'use strict';

const LIBRARY = '/libheif-1.23.7/';
importScripts(LIBRARY + 'libheif.js');

// The library fills in the object it is given, and may be ready before
// libheif() returns.
const library = new Promise((resolve, reject) => {
  const module = {
    locateFile: (name) => LIBRARY + name,
    onRuntimeInitialized: () => resolve(module),
    onAbort: reject,
  };
  libheif(module);
});

// Takes the file, answers { width, height, pixels } (RGBA) or { error }.
onmessage = async ({ data }) => {
  let images = [];
  try {
    const { HeifDecoder } = await library;
    images = new HeifDecoder().decode(new Uint8Array(data));
    const image = images.find((i) => i.is_primary()) || images[0];
    if (!image) throw new Error('no image');
    const width = image.get_width(), height = image.get_height();
    const target = { width, height, data: new Uint8ClampedArray(width * height * 4) };
    await new Promise((done, failed) =>
      image.display(target, (result) => (result ? done() : failed(new Error('decode')))));
    postMessage({ width, height, pixels: target.data }, [target.data.buffer]);
  } catch (error) {
    postMessage({ error: String(error) });
  } finally {
    for (const image of images) image.free();
  }
};
