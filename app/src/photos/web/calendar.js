// SPDX-License-Identifier: MIT
// The Calendario tab: the events that the clock shows. Uses $ and api() from
// app.js, and its colors: they follow the photo on the clock.
'use strict';

const KIND_ICON = Object.fromEntries([...document.querySelectorAll('[data-kind]')]
  .map((button) => [button.dataset.kind, button.querySelector('svg')]));
const REPEATS = { daily: 'Todos los días', weekly: 'Todas las semanas', monthly: 'Todos los meses', yearly: 'Todos los años' };
// In minutes before; a whole day is announced at 9:00.
const NOTICES = [[0, 'A la hora'], [10, '10 minutos antes'], [60, '1 hora antes'], [1440, 'El día anterior'], [-1, 'No avisar']];
const DAY_NOTICES = [[0, 'Ese día, a las 9:00'], [1440, 'El día anterior, a las 9:00'], [-1, 'No avisar']];
const FIELDS = {
  title: 'Escribí un título.', date: 'Elegí una fecha.', time: 'Elegí una hora.',
  old: 'Esa fecha ya pasó hace más de un año.',
};

let events = [];
let editing = null;     // the event in the form; null: a new one
let kind = 'event';
let allDay = false;

// "2027-01-15" as a local day: new Date() would read it as UTC.
const toDay = (iso) => { const [y, m, d] = iso.split('-').map(Number); return new Date(y, m - 1, d); };
const toIso = (day) => [day.getFullYear(), day.getMonth() + 1, day.getDate()].map((n) => String(n).padStart(2, '0')).join('-');

// ---- The list -------------------------------------------------------------

async function refreshEvents() {
  try {
    drawEvents((await api('GET', '/api/events')).events);
  } catch {
    $('events-notice').textContent = 'No encuentro el reloj. Fijate que esté prendido y en la misma Wi-Fi.';
  }
}

function drawEvents(next) {
  events = next;
  const coming = events.filter((e) => e.next), past = events.filter((e) => !e.next);
  $('events-notice').textContent = events.length ? '' : 'Todavía no hay eventos. Lo que agregues aparece en el reloj.';
  for (const [id, list] of [['next-events', coming], ['past-events', past]]) {
    $(id).hidden = !list.length;
    $(id).querySelector('.list').replaceChildren(...list.map(eventRow));
  }
}

function describe(event) {
  const days = event.next ? Math.round((toDay(event.next) - toDay(toIso(new Date()))) / 86400000) : NaN;
  return [
    days === 0 ? 'Hoy' : days === 1 ? 'Mañana' : '',
    event.time || (event.kind === 'birthday' ? '' : 'Todo el día'),
    REPEATS[event.repeat] || '',
  ].filter(Boolean).join(' · ');
}

function eventRow(event) {
  const day = toDay(event.next || event.date);
  const button = document.createElement('button');
  button.type = 'button';
  const element = (tag, text, className = '') => Object.assign(document.createElement(tag), { textContent: text, className });
  const date = element('span', '', 'day');
  date.append(element('b', day.getDate()), element('span', day.toLocaleDateString('es-AR', { month: 'short' }).replace('.', '')));
  const what = element('span', '', 'what');
  what.append(element('span', event.title), element('small', describe(event)));
  button.append(date, what, KIND_ICON[event.kind].cloneNode(true));
  button.onclick = () => openEvent(event);
  return button;
}

// ---- The form -------------------------------------------------------------

function openEvent(event, day = '') {
  editing = event;
  kind = event?.kind || 'event';
  allDay = event ? !event.time : false;
  const soon = new Date(Date.now() + 3600000); // the next whole hour
  $('event-title').textContent = event ? 'Editar evento' : 'Nuevo evento';
  $('event-name').value = event?.title || '';
  $('event-date').value = event?.date || day || toIso(soon);
  $('event-time').value = event?.time || `${String(soon.getHours()).padStart(2, '0')}:00`;
  $('event-repeat').value = event?.repeat || 'never';
  $('event-delete').hidden = !event;
  showError('');
  drawForm(event ? event.notify : 0);
  $('event').showModal();
}

function drawForm(notify = Number($('event-notify').value)) {
  const birthday = kind === 'birthday', wholeDay = birthday || allDay;
  for (const button of document.querySelectorAll('[data-kind]'))
    button.setAttribute('aria-pressed', button.dataset.kind === kind);
  $('event-name').placeholder = { event: 'Por ejemplo, Dentista', reminder: 'Por ejemplo, Sacar la basura', birthday: 'Por ejemplo, Cumpleaños de Ana' }[kind];
  $('all-day').hidden = $('event-repeat-row').hidden = birthday; // every year, the whole day
  $('all-day').setAttribute('aria-pressed', allDay);
  $('event-time-row').hidden = wholeDay;
  const notices = wholeDay ? DAY_NOTICES : NOTICES;
  $('event-notify').replaceChildren(...notices.map(([value, text]) => new Option(text, value)));
  $('event-notify').value = notices.some(([value]) => value === notify) ? notify : 0;
}

function showError(text) {
  $('event-error').textContent = text;
  $('event-error').hidden = !text;
}

// Sends a change; the answer is the new list.
async function changeEvents(method, path, body) {
  const buttons = $('event').querySelectorAll('.buttons button');
  for (const button of buttons) button.disabled = true;
  try {
    drawEvents((await api(method, path, body)).events);
    $('event').close();
  } catch (error) {
    if (error.status === 404) refreshEvents(); // deleted from another phone
    showError(FIELDS[error.message]
      || (error.status === 404 ? 'Este evento ya no está: lo borraron desde otro lado.'
        : error.status === 507 ? 'El calendario está lleno. Borrá algún evento para agregar más.'
          : error.status ? 'El reloj no pudo guardar el cambio.' : 'Se cortó la conexión con el reloj.'));
  }
  for (const button of buttons) button.disabled = false;
}

$('event').querySelector('form').onsubmit = (e) => {
  e.preventDefault(); // it closes when the clock has it
  const wholeDay = kind === 'birthday' || allDay;
  const event = {
    kind, title: $('event-name').value, date: $('event-date').value,
    repeat: kind === 'birthday' ? 'yearly' : $('event-repeat').value,
    notify: Number($('event-notify').value),
  };
  if (!wholeDay) event.time = $('event-time').value.slice(0, 5); // some browsers add the seconds
  const missing = !event.title.trim() ? 'title' : !event.date ? 'date' : !wholeDay && !event.time ? 'time' : '';
  if (missing) showError(FIELDS[missing]);
  else if (editing) changeEvents('PUT', `/api/events/${editing.id}`, event);
  else changeEvents('POST', '/api/events', event);
};
$('event-delete').onclick = () => changeEvents('DELETE', `/api/events/${editing.id}`);
$('add-event').onclick = () => openEvent(null);
$('all-day').onclick = () => { allDay = !allDay; drawForm(); };
for (const button of document.querySelectorAll('[data-kind]'))
  button.onclick = () => { kind = button.dataset.kind; drawForm(); };

// ---- The tabs -------------------------------------------------------------

function showTab() {
  // #2027-01-15, from the clock's QR code: a new event that day, only once.
  const day = location.hash.match(/^#(\d{4}-\d{2}-\d{2})$/)?.[1];
  if (day) history.replaceState(null, '', '#calendario');
  const calendar = location.hash === '#calendario';
  $('fotos-page').hidden = calendar;
  $('calendar-page').hidden = !calendar;
  for (const link of document.querySelectorAll('nav a'))
    link.setAttribute('aria-current', (link.hash === '#calendario') === calendar ? 'page' : 'false');
  if (calendar) refreshEvents();
  if (day && !$('event').open) openEvent(null, day);
}

window.addEventListener('hashchange', showTab);
document.addEventListener('visibilitychange', () => { if (!document.hidden && !$('calendar-page').hidden) refreshEvents(); });
showTab();
