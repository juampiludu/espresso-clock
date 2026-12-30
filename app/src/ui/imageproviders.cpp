// SPDX-License-Identifier: MIT
#include "imageproviders.h"

#include "frostprovider.h"
#include "iconprovider.h"
#include "qrprovider.h"
#include "roundedprovider.h"

#include <QQmlEngine>

void addImageProviders(QQmlEngine &engine)
{
    engine.addImageProvider(QStringLiteral("icon"), new IconProvider);
    engine.addImageProvider(QStringLiteral("frost"), new FrostProvider);
    engine.addImageProvider(QStringLiteral("qr"), new QrProvider);
    engine.addImageProvider(QStringLiteral("rounded"), new RoundedProvider);
}
