// SPDX-License-Identifier: GPL-3.0-or-later
#include "qrimageprovider.h"

#include <QUrl>

#include <qrcodegen.hpp>

QImage QrImageProvider::render(const QString &text)
{
    using qrcodegen::QrCode;
    const QByteArray utf8 = text.toUtf8();
    const QrCode qr = QrCode::encodeText(utf8.constData(), QrCode::Ecc::MEDIUM);
    constexpr int kBorder = 4;
    const int side = qr.getSize() + 2 * kBorder;
    QImage img(side, side, QImage::Format_Grayscale8);
    img.fill(255);
    for (int y = 0; y < qr.getSize(); ++y)
        for (int x = 0; x < qr.getSize(); ++x)
            if (qr.getModule(x, y))
                img.setPixel(x + kBorder, y + kBorder, qRgb(0, 0, 0));
    return img;
}

QImage QrImageProvider::requestImage(const QString &id, QSize *size, const QSize &requestedSize)
{
    QImage img = render(QUrl::fromPercentEncoding(id.toUtf8()));
    const int want = std::max(requestedSize.width(), requestedSize.height());
    if (want > img.width()) {
        const int scale = std::max(1, want / img.width());
        img = img.scaled(img.width() * scale, img.height() * scale, Qt::IgnoreAspectRatio, Qt::FastTransformation);
    }
    if (size)
        *size = img.size();
    return img;
}
