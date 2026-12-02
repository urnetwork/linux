// The extender import screen's QR reading (connect/EXTENDER.md K8): the text of
// the first QR code in a decoded image's pixels, through zxing-cpp.
//
// Builds with zxing-cpp 2.2 and newer: the AppImage's Ubuntu 24.04 has 2.2.1,
// and the Flatpak builds 3.x from source (meson.build). Header-only and free of
// GTK and the SDK, so tests/QrDecodeTest.cpp reads the codes the vendored
// encoder (third_party/qrcodegen) makes. ExtenderImportSheet.cpp hands it a
// pixbuf's pixels.
// SPDX-License-Identifier: MPL-2.0
#pragma once

#include <cstdint>
#include <optional>
#include <string>

#include <ZXing/ReadBarcode.h>

namespace urnw::qr_decode {

// QR codes of models 1 and 2, and no Micro QR or rMQR code: a share code is
// never one, and their readers also try the finder patterns a QR code that did
// not decode leaves over. Up to zxing-cpp 2.3 BarcodeFormat::QRCode says
// exactly that; from 3.0 it is the whole QR symbology, all four, and the two
// models have formats of their own.
inline ZXing::BarcodeFormats QrCodeFormats() {
#if defined(ZXING_VERSION_MAJOR) && ZXING_VERSION_MAJOR >= 3
  return ZXing::BarcodeFormat::QRCodeModel1 | ZXing::BarcodeFormat::QRCodeModel2;
#else
  return ZXing::BarcodeFormat::QRCode;
#endif
}

// The text of the first QR code in `pixels`: `height` rows of `rowStride` bytes,
// each `width` pixels of `channels` bytes whose first three are R, G and B.
// nullopt when there is none. Throws std::exception when zxing-cpp refuses the
// image.
inline std::optional<std::string> DecodeQr(const std::uint8_t* pixels, int width, int height,
                                           int rowStride, int channels) {
  // ImageFormat::RGB with an EXPLICIT pixel stride, which is what reads an
  // RGBA pixbuf correctly: the format says "R at +0, G at +1, B at +2" and the
  // stride says how far to the next pixel, so a 4-channel buffer is read as
  // RGB with the alpha byte stepped over. The named RGBA/RGBX constants are
  // deliberately avoided -- zxing-cpp 2.2 spells it RGBX and 2.3 deprecates
  // that in favour of RGBA, and this build has to compile against both.
  const ZXing::ImageView image(pixels, width, height, ZXing::ImageFormat::RGB, rowStride,
                               channels);
  ZXing::ReaderOptions options;
  options.setFormats(QrCodeFormats());
  // a photo of a screen is rotated, skewed and often inverted by a dark theme
  options.setTryHarder(true);
  options.setTryRotate(true);
  options.setTryInvert(true);
  for (const auto& result : ZXing::ReadBarcodes(image, options)) {
    if (result.isValid() && !result.text().empty()) return result.text();
  }
  return std::nullopt;
}

}  // namespace urnw::qr_decode
