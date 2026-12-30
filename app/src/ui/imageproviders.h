// SPDX-License-Identifier: MIT
#pragma once

class QQmlEngine;

// Adds everything the UI loads through image://: icon, frost, qr and rounded.
// The engine takes ownership of the providers.
void addImageProviders(QQmlEngine &engine);
