// SPDX-License-Identifier: MIT
//
// Calendar math for the Calendario page, as a plain ES module so it can be
// unit-tested without a UI (tests/tst_ui.cpp loads it with QJSEngine).
// Months are 0-based, as in JavaScript's Date.

export const monthNames = ["Enero", "Febrero", "Marzo", "Abril", "Mayo", "Junio", "Julio",
                           "Agosto", "Septiembre", "Octubre", "Noviembre", "Diciembre"];
export const dayNames = ["Domingo", "Lunes", "Martes", "Miércoles", "Jueves", "Viernes", "Sábado"];

// "2027-1-15": how Agenda.marks() names a day.
export function dayKey(date) {
    return date.getFullYear() + "-" + (date.getMonth() + 1) + "-" + date.getDate();
}

// "2027-01-15"
export function isoDay(date) {
    return [date.getFullYear(), date.getMonth() + 1, date.getDate()].map(n => String(n).padStart(2, "0")).join("-");
}

// The Monday on or before the 1st.
export function firstCell(year, month) {
    const offset = (new Date(year, month, 1).getDay() + 6) % 7; // Monday = 0
    return new Date(year, month, 1 - offset);
}

// The six weeks shown for a month: 42 cells. `marks`: the days of the month
// with a holiday or an event, from Agenda.
export function monthCells(year, month, today, marks) {
    const first = firstCell(year, month);
    const cells = [];
    for (let i = 0; i < 42; ++i) {
        const d = new Date(first.getFullYear(), first.getMonth(), first.getDate() + i);
        const inMonth = d.getMonth() === month;
        const mark = inMonth && marks[dayKey(d)] || {};
        cells.push({
            date: d,
            day: d.getDate(),
            weekday: d.getDay(),
            inMonth: inMonth,
            isToday: dayKey(d) === dayKey(today),
            holiday: mark.holiday === true,
            event: mark.event === true,
        });
    }
    return cells;
}

// ISO 8601 week number: weeks start on Monday and week 1 holds the first
// Thursday of the year.
export function isoWeek(date) {
    const d = new Date(Date.UTC(date.getFullYear(), date.getMonth(), date.getDate()));
    const weekday = d.getUTCDay() || 7;
    d.setUTCDate(d.getUTCDate() + 4 - weekday);
    const yearStart = Date.UTC(d.getUTCFullYear(), 0, 1);
    return Math.ceil(((d - yearStart) / 86400000 + 1) / 7);
}
