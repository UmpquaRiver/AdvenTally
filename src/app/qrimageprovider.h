// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QQuickImageProvider>

/**
 * image://qr/<percent-encoded text>: a black-on-white QR code with a quiet
 * zone, scaled with whole pixels per module so it stays sharp.
 */
class QrImageProvider final : public QQuickImageProvider {
public:
    QrImageProvider() : QQuickImageProvider(QQuickImageProvider::Image) {}
    QImage requestImage(const QString &id, QSize *size, const QSize &requestedSize) override;

    /** The QR code for text, one pixel per module including a 4-module border. */
    static QImage render(const QString &text);
};
