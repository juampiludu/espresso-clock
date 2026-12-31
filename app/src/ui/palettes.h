// SPDX-License-Identifier: MIT
#pragma once

#include <QColor>
#include <QList>
#include <QObject>
#include <QString>
#include <QVariantList>
#include <QtQml/qqmlregistration.h>

// One of the hand-tuned palettes of the design ("Sistema de color" on the
// canvas). Every color the UI shows comes from these three, plus white text:
//   accent   - active and selected things (tab pill, toggles, slider fill);
//   onAccent - text and icons drawn on the accent;
//   deep     - dark background and scrim tint;
//   slider   - slider fills: the accent's tertiary (ColorScience::tertiary).
class Palette
{
    Q_GADGET
    QML_VALUE_TYPE(palette)
    Q_PROPERTY(QString id MEMBER id CONSTANT)
    Q_PROPERTY(QString name MEMBER name CONSTANT)
    Q_PROPERTY(QColor accent MEMBER accent CONSTANT)
    Q_PROPERTY(QColor onAccent MEMBER onAccent CONSTANT)
    Q_PROPERTY(QColor deep MEMBER deep CONSTANT)
    Q_PROPERTY(QColor slider MEMBER slider CONSTANT)

public:
    QString id;
    QString name; // Spanish, for the settings screen
    QColor accent;
    QColor onAccent;
    QColor deep;
    QColor slider;

    bool operator==(const Palette &other) const { return id == other.id; }
};

// The photo only suggests a color; Palettes decides. pick() keeps the hue of
// the suggestion and snaps it to the nearest palette, so a neon green photo
// gets the soft "Salvia" and a bright red one "Terracota". A greyish or
// unknown color gets the neutral "Grafito".
class Palettes : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON

public:
    using QObject::QObject;

    Q_INVOKABLE Palette pick(const QColor &suggestion) const { return pickFor(suggestion); }
    Q_INVOKABLE Palette byId(const QString &id) const;
    // Every palette, for the settings screen.
    Q_INVOKABLE QVariantList list() const;

    static const QList<Palette> &all(); // the eight hued palettes, then Grafito
    static Palette pickFor(const QColor &suggestion);
};
