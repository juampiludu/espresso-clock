// SPDX-License-Identifier: MIT
// The web page of espresso-photos. No framework and no build step: it is
// served from the tablet, to one person at a time.
'use strict';

const LONG_SIDE = 2048; // PhotoRender::kSourceSide
const $ = (id) => document.getElementById(id);
let state = { photos: [], current: '', every: 30, max: 500 };
let selected = null;    // the photo whose dialog is open
let uploading = false;

// ---- The clock's API ------------------------------------------------------

async function api(method, path, body) {
  const options = { method };
  if (body instanceof Blob) options.body = body;
  else if (body) options.body = JSON.stringify(body);
  const reply = await fetch(path, options);
  const json = await reply.json().catch(() => ({}));
  if (!reply.ok) throw Object.assign(new Error(json.error || reply.status), { status: reply.status });
  return json;
}

async function refresh() {
  try {
    apply(await api('GET', '/api/state'));
  } catch {
    $('subtitle').textContent = 'No encuentro el reloj. Fijate que esté prendido y en la misma Wi-Fi.';
  }
}

// Sends a change and shows the state that comes back.
async function change(method, path, body) {
  try {
    apply(await api(method, path, body));
    return true;
  } catch (error) {
    if (error.status === 404) refresh(); // someone else deleted it
    notice(error.status ? 'El reloj no pudo guardar el cambio.' : 'Se cortó la conexión con el reloj.');
    return false;
  }
}

const picture = (photo, kind) => `/photos/${photo.id}/${photo.rev}/${kind}`;

// ---- Drawing --------------------------------------------------------------

const rgb = (hex) => [1, 3, 5].map((i) => parseInt(hex.slice(i, i + 2), 16)).join(',');

function paint(element, photo) {
  element.style.setProperty('--accent', rgb(photo.accent));
  element.style.setProperty('--on', rgb(photo.onAccent));
  element.style.setProperty('--deep', rgb(photo.deep));
  element.style.setProperty('--scrim', photo.scrim);
}

function notice(text) {
  $('notice').textContent = text;
  $('notice').hidden = !text;
}

function apply(next) {
  const same = JSON.stringify(next) === JSON.stringify(state);
  state = next;
  const current = state.photos.find((p) => p.id === state.current);
  $('subtitle').textContent = current ? 'Así se ve ahora' : 'Todavía no hay fotos. Agregá la primera.';
  if (same) return;

  $('now').hidden = !current;
  $('interval').hidden = $('library').hidden = !state.photos.length;
  if (current) {
    paint(document.documentElement, current);
    $('backdrop').style.backgroundImage = `url(${picture(current, 'frost')})`;
    preview($('now'), current);
  }
  for (const button of document.querySelectorAll('[data-every]'))
    button.setAttribute('aria-pressed', Number(button.dataset.every) === state.every);

  const rotating = state.photos.filter((p) => p.rotating).length;
  $('summary').textContent = `${state.photos.length} ${state.photos.length === 1 ? 'foto' : 'fotos'} · ${rotating} en la presentación`;
  $('grid').replaceChildren(...state.photos.map(tile));

  if (selected) {
    selected = state.photos.find((p) => p.id === selected.id) || null;
    if (selected) drawPhoto();
    else for (const dialog of document.querySelectorAll('dialog[open]')) dialog.close();
  }
}

function tile(photo) {
  const button = document.createElement('button');
  button.type = 'button';
  button.classList.toggle('off', !photo.rotating);
  button.classList.toggle('current', photo.id === state.current);
  button.setAttribute('aria-label', photo.name + (photo.rotating ? ', en la presentación' : ', fuera de la presentación'));
  const image = new Image();
  image.loading = 'lazy';
  image.alt = '';
  image.src = picture(photo, 'thumb');
  button.append(image);
  button.insertAdjacentHTML('beforeend', '<svg viewBox="0 0 24 24"><path d="M5 12.5l4.5 4.5L19 7.5"/></svg>');
  button.onclick = () => { selected = photo; drawPhoto(); $('photo').showModal(); };
  return button;
}

// ---- Preview of the Reloj tab ---------------------------------------------

const RAIN = 'M7 15h10a4 4 0 0 0 .6-7.95A5.5 5.5 0 0 0 7.1 6.1 4.5 4.5 0 0 0 7 15zM9 18l-1 2.5M13 18l-1 2.5M17 18l-1 2.5';
const STORM = 'M7 15h10a4 4 0 0 0 .6-7.95A5.5 5.5 0 0 0 7.1 6.1 4.5 4.5 0 0 0 7 15zM12.5 15.5l-2 3.5h3l-2 3.5';
const SAMPLE = [[RAIN, 26, 20], [STORM, 29, 18], [STORM, 31, 19], [RAIN, 37, 22], [RAIN, 31, 22]];

const scaler = new ResizeObserver((entries) => {
  for (const { target, contentRect } of entries)
    if (target.firstElementChild) target.firstElementChild.style.transform = `scale(${contentRect.width / 1024})`;
});

function preview(box, photo) {
  if (!box.firstElementChild) {
    box.append($('screen').content.cloneNode(true));
    box.setAttribute('role', 'img');
    box.setAttribute('aria-label', 'Vista previa del reloj');
    scaler.observe(box);
    tick();
  }
  paint(box, photo);
  box.querySelector('.shot').src = picture(photo, 'screen');
}

function tick() {
  const now = new Date();
  const time = [now.getHours(), now.getMinutes()].map((n) => String(n).padStart(2, '0')).join(':');
  const date = now.toLocaleDateString('es-AR', { weekday: 'long', day: 'numeric', month: 'long' });
  const days = SAMPLE.map(([icon, max, min], i) => {
    const day = new Date(now.getFullYear(), now.getMonth(), now.getDate() + i);
    const name = i ? day.toLocaleDateString('es-AR', { weekday: 'short' }).replace('.', '') : 'Hoy';
    return `<span><i>${name[0].toUpperCase() + name.slice(1)}</i><svg viewBox="0 0 24 24"><path d="${icon}"/></svg><span><b>${max}° <i>${min}°</i></b></span></span>`;
  }).join('');
  for (const screen of document.querySelectorAll('.screen')) {
    screen.querySelector('.time').textContent = time;
    screen.querySelector('.date').textContent = date[0].toUpperCase() + date.slice(1);
    screen.querySelector('.days').innerHTML = days;
  }
}

// ---- One photo ------------------------------------------------------------

function drawPhoto() {
  for (const id of ['photo', 'confirm', 'cropper']) paint($(id), selected);
  preview($('photo-preview'), selected);
  $('rotating').setAttribute('aria-pressed', selected.rotating);
  $('confirm-text').textContent = !state.card || state.card.state === 'none'
    ? 'Se borra del reloj.' : 'Se borra del reloj y de la tarjeta de memoria.';
}

$('show').onclick = async () => {
  if (await change('PUT', '/api/show', { current: selected.id })) $('photo').close();
};
$('rotating').onclick = () => change('PATCH', `/api/photos/${selected.id}`, { rotating: !selected.rotating });
$('delete').onclick = () => $('confirm').showModal();
$('confirm-delete').onclick = () => {
  change('DELETE', `/api/photos/${selected.id}`);
  $('confirm').close();
  $('photo').close();
};
$('photo').addEventListener('close', () => { selected = null; });
for (const button of document.querySelectorAll('[data-close]'))
  button.onclick = () => button.closest('dialog').close();
for (const button of document.querySelectorAll('[data-every]'))
  button.onclick = () => change('PUT', '/api/show', { every: Number(button.dataset.every) });

// ---- Adjust: the same numbers as PhotoRender::cropRect() ---------------------

let crop = { x: 0.5, y: 0.5, zoom: 1 };
const clamp = (v, lo, hi) => Math.min(hi, Math.max(lo, v));

// Sizes in the stage: the frame, and the whole photo behind it.
function layout() {
  const stage = $('stage').getBoundingClientRect();
  const image = $('whole');
  const fw = Math.min(stage.width - 40, 512, (stage.height - 40) * 1024 / 600);
  const fh = fw * 600 / 1024;
  const aspect = image.naturalWidth / image.naturalHeight || 1024 / 600;
  const w = Math.max(fw, fh * aspect) * crop.zoom;
  const h = w / aspect;
  return { fw, fh, w, h, fx: (stage.width - fw) / 2, fy: (stage.height - fh) / 2 };
}

function drawCrop() {
  const l = layout();
  Object.assign($('frame').style, { left: `${l.fx}px`, top: `${l.fy}px`, width: `${l.fw}px`, height: `${l.fh}px` });
  Object.assign($('whole').style, {
    width: `${l.w}px`, height: `${l.h}px`,
    left: `${l.fx - (l.w - l.fw) * crop.x}px`, top: `${l.fy - (l.h - l.fh) * crop.y}px`,
  });
  $('zoom').value = crop.zoom;
}

$('adjust').onclick = () => {
  crop = { ...selected.crop };
  $('whole').src = picture(selected, 'source');
  $('cropper').showModal();
  preview($('frame-preview'), selected);
  drawCrop();
};
$('whole').onload = drawCrop;
new ResizeObserver(drawCrop).observe($('stage'));
$('zoom').oninput = () => { crop.zoom = Number($('zoom').value); drawCrop(); };
$('save').onclick = async () => {
  $('save').disabled = true;
  if (await change('PATCH', `/api/photos/${selected.id}`, { crop })) $('cropper').close();
  $('save').disabled = false;
};

// One finger (or the mouse) moves the photo, two fingers zoom it.
const pointers = new Map();
const spread = () => {
  const [a, b] = [...pointers.values()];
  return Math.hypot(a.x - b.x, a.y - b.y);
};
$('stage').onpointerdown = (e) => {
  $('stage').setPointerCapture(e.pointerId);
  pointers.set(e.pointerId, { x: e.clientX, y: e.clientY });
};
$('stage').onpointermove = (e) => {
  const last = pointers.get(e.pointerId);
  if (!last) return;
  const before = pointers.size === 2 ? spread() : 0;
  pointers.set(e.pointerId, { x: e.clientX, y: e.clientY });
  if (before) {
    crop.zoom = clamp(crop.zoom * spread() / before, 1, 3);
  } else if (pointers.size === 1) {
    const l = layout();
    if (l.w - l.fw > 1) crop.x = clamp(crop.x - (e.clientX - last.x) / (l.w - l.fw), 0, 1);
    if (l.h - l.fh > 1) crop.y = clamp(crop.y - (e.clientY - last.y) / (l.h - l.fh), 0, 1);
  }
  drawCrop();
};
$('stage').onpointerup = $('stage').onpointercancel = (e) => pointers.delete(e.pointerId);
$('stage').onwheel = (e) => {
  e.preventDefault();
  crop.zoom = clamp(crop.zoom * Math.exp(-e.deltaY / 500), 1, 3);
  drawCrop();
};

// ---- Uploads --------------------------------------------------------------

// HEIC: what iPhones save, and some Androids. Only Safari reads it.
async function isHeic(file) {
  const start = new TextDecoder('latin1').decode(await file.slice(4, 12).arrayBuffer());
  return /^ftyp(hei[cxms]|hev[cxms]|mif1|msf1)/.test(start);
}

let heicWorker = null; // kept for the rest of the batch
async function decodeHeic(file) {
  heicWorker ||= new Worker('/heic.js');
  const bytes = await file.arrayBuffer();
  const { width, height, pixels, error } = await new Promise((done, failed) => {
    heicWorker.onmessage = ({ data }) => done(data);
    heicWorker.onerror = () => failed(new Error('worker'));
    heicWorker.postMessage(bytes, [bytes]);
  });
  if (error) throw new Error(error);
  const canvas = document.createElement('canvas');
  canvas.width = width;
  canvas.height = height;
  canvas.getContext('2d', { alpha: false }).putImageData(new ImageData(pixels, width, height), 0, 0);
  return canvas;
}

// Shrinks the photo here, where there is CPU to spare. It also turns it
// upright and leaves out where it was taken: only the pixels are sent.
async function shrink(file) {
  const url = URL.createObjectURL(file);
  try {
    let picture = new Image();
    picture.src = url;
    try {
      await picture.decode();
    } catch (error) {
      if (!await isHeic(file)) throw error;
      picture = await decodeHeic(file);
    }
    const width = picture.naturalWidth || picture.width, height = picture.naturalHeight || picture.height;
    const scale = Math.min(1, LONG_SIDE / Math.max(width, height));
    const canvas = document.createElement('canvas');
    canvas.width = Math.max(1, Math.round(width * scale));
    canvas.height = Math.max(1, Math.round(height * scale));
    const context = canvas.getContext('2d', { alpha: false });
    context.imageSmoothingQuality = 'high';
    context.drawImage(picture, 0, 0, canvas.width, canvas.height);
    if (picture.getContext) picture.width = picture.height = 0; // phones are slow to free it
    const blob = await new Promise((done) => canvas.toBlob(done, 'image/jpeg', 0.9));
    canvas.width = canvas.height = 0;
    if (!blob) throw new Error('canvas');
    return blob;
  } finally {
    URL.revokeObjectURL(url);
  }
}

const pause = (ms) => new Promise((done) => setTimeout(done, ms));

async function send(file, number, of) {
  const blob = await shrink(file);
  const path = `/api/photos?name=${encodeURIComponent(file.name)}&n=${number}&of=${of}`;
  for (let attempt = 1; ; ++attempt) {
    try {
      return await api('POST', path, blob);
    } catch (error) {
      // An answer is final; a dropped connection deserves two more tries.
      if (error.status || attempt === 3) throw error;
      await pause(1500 * attempt);
    }
  }
}

async function upload(files) {
  files = [...files];
  if (uploading || !files.length) return;
  uploading = true;
  notice('');
  $('add').hidden = true;
  $('drop').hidden = true;
  $('progress').hidden = false;
  const failed = [];
  let full = false;
  for (const [i, file] of files.entries()) {
    $('count').textContent = `${i + 1} de ${files.length}`;
    $('bar').firstElementChild.style.width = `${(i + 0.5) / files.length * 100}%`;
    try {
      await send(file, i + 1, files.length);
    } catch (error) {
      if (error.status === 507) { full = true; break; }
      failed.push(file.name);
    }
    await refresh();
  }
  heicWorker?.terminate(); // frees its memory
  heicWorker = null;
  uploading = false;
  $('add').hidden = false;
  $('drop').hidden = false;
  $('progress').hidden = true;
  $('files').value = '';
  if (full) notice(`El reloj ya tiene ${state.max} fotos. Borrá alguna para agregar más.`);
  else if (failed.length) notice(`No se pudieron agregar:\n${failed.join('\n')}`);
}

$('add').onclick = () => $('files').click();
$('files').onchange = () => upload($('files').files);
const hasFiles = (e) => e.dataTransfer && [...e.dataTransfer.types].includes('Files');
document.ondragover = (e) => { if (hasFiles(e)) { e.preventDefault(); document.body.classList.add('dragging'); } };
document.ondragleave = (e) => { if (!e.relatedTarget) document.body.classList.remove('dragging'); };
document.ondrop = (e) => {
  if (!hasFiles(e)) return;
  e.preventDefault();
  document.body.classList.remove('dragging');
  upload(e.dataTransfer.files);
};

// ---- Start ----------------------------------------------------------------

refresh();
setInterval(() => { if (!document.hidden) { tick(); if (!uploading) refresh(); } }, 5000);
document.onvisibilitychange = () => { if (!document.hidden) { tick(); refresh(); } };
