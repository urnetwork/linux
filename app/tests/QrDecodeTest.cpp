// The extender import screen's QR reading (src/QrDecode.hpp): codes the vendored
// encoder makes, as the share sheet draws them, read back through zxing-cpp at
// whichever version this build links, and the import sheet's call site.
//
// meson builds this into the unit binary when zxing-cpp is there: the GUI builds
// require it, and the daemon image has none.
// SPDX-License-Identifier: MPL-2.0
#include "TestHarness.hpp"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include <qrcodegen.hpp>

#include "QrDecode.hpp"
#include "WiringSource.hpp"

namespace {

using urnw::qr_decode::DecodeQr;

// Rows of '#' (dark) and '.' (light).
using Modules = std::vector<std::string>;

// A share code's shape: a few hundred bytes of URL-safe text.
const std::string kShareCode = [] {
  std::string text = "urx1:";
  for (int i = 0; i < 180; ++i) {
    text += "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-_"[(i * 37 + i / 7) % 64];
  }
  return text;
}();

// The share sheet's encoding: level H (ExtenderShareSheet.cpp).
Modules Encode(const std::string& text) {
  const qrcodegen::QrCode qr =
      qrcodegen::QrCode::encodeText(text.c_str(), qrcodegen::QrCode::Ecc::HIGH);
  Modules modules;
  for (int y = 0; y < qr.getSize(); ++y) {
    std::string row;
    for (int x = 0; x < qr.getSize(); ++x) row += qr.getModule(x, y) ? '#' : '.';
    modules.push_back(row);
  }
  return modules;
}

Modules RotatedClockwise(const Modules& modules) {
  const size_t rows = modules.size();
  const size_t columns = modules[0].size();
  Modules out(columns, std::string(rows, '.'));
  for (size_t y = 0; y < rows; ++y) {
    for (size_t x = 0; x < columns; ++x) out[x][rows - 1 - y] = modules[y][x];
  }
  return out;
}

// An image as a pixbuf holds one.
struct Image {
  std::vector<std::uint8_t> pixels;
  int width = 0;
  int height = 0;
  int rowStride = 0;
  int channels = 3;

  std::optional<std::string> Decode() const {
    return DecodeQr(pixels.data(), width, height, rowStride, channels);
  }
};

// The modules at `unit` pixels each in the share sheet's quiet zone of 4. Bytes
// that are no R, G or B (the alpha channel and `padding` bytes after each row)
// carry noise, so a reader that does not step over them reads garbage.
Image Draw(const Modules& modules, int unit, int channels = 3, int padding = 0,
           bool inverted = false) {
  constexpr int kQuiet = 4;
  const int rows = static_cast<int>(modules.size());
  const int columns = static_cast<int>(modules[0].size());
  Image image;
  image.width = (columns + 2 * kQuiet) * unit;
  image.height = (rows + 2 * kQuiet) * unit;
  image.channels = channels;
  image.rowStride = image.width * channels + padding;
  image.pixels.resize(static_cast<size_t>(image.rowStride) * static_cast<size_t>(image.height));
  for (size_t i = 0; i < image.pixels.size(); ++i) {
    image.pixels[i] = static_cast<std::uint8_t>(i * 151 + i / 13);
  }
  for (int y = 0; y < image.height; ++y) {
    for (int x = 0; x < image.width; ++x) {
      const int my = y / unit - kQuiet;
      const int mx = x / unit - kQuiet;
      const bool dark = my >= 0 && my < rows && mx >= 0 && mx < columns &&
                        modules[static_cast<size_t>(my)][static_cast<size_t>(mx)] == '#';
      const std::uint8_t value = dark != inverted ? 0 : 255;
      for (int c = 0; c < 3; ++c) {
        image.pixels[static_cast<size_t>(y) * static_cast<size_t>(image.rowStride) +
                     static_cast<size_t>(x) * static_cast<size_t>(channels) +
                     static_cast<size_t>(c)] = value;
      }
    }
  }
  return image;
}

// What the share sheet draws over the centre: a paper plate a little larger
// than 0.22 of the code with an ink glyph on it, here a square.
void CoverCentre(Image& image) {
  const auto fill = [&image](double fraction, std::uint8_t value) {
    const int side = static_cast<int>(image.width * fraction);
    const int left = (image.width - side) / 2;
    const int top = (image.height - side) / 2;
    for (int y = top; y < top + side; ++y) {
      for (int x = left * image.channels; x < (left + side) * image.channels; ++x) {
        image.pixels[static_cast<size_t>(y) * static_cast<size_t>(image.rowStride) +
                     static_cast<size_t>(x)] = value;
      }
    }
  };
  fill(0.25, 255);
  fill(0.22, 0);
}

bool Reads(const Image& image, const std::string& text) {
  return image.Decode() == std::optional<std::string>(text);
}

// "URNET" as a Micro QR code (13 modules square) and as an rMQR code (27 x 11).
const Modules kMicroQr = {
    "#######.#.#.#",
    "#.....#...###",
    "#.###.#.###.#",
    "#.###.#...##.",
    "#.###.#.##..#",
    "#.....#..#.##",
    "#######..#..#",
    "........#.##.",
    "###.#...#....",
    ".......##.###",
    "#######.###..",
    ".##.#..#..##.",
    "###..#..####.",
};
const Modules kRmqr = {
    "#######.#.#.#.#.#.#.#.#.###",
    "#.....#..##.#..###..#.#...#",
    "#.###.#....#..#.##...#.##.#",
    "#.###.#.######.....#..#.#..",
    "#.###.#..#.#.##.#.......#.#",
    "#.....#.###..##.#..####..#.",
    "#######.......#.#...#.#####",
    "........#.######.###..#...#",
    "####.#..#.###.###.#####.#.#",
    "#.#..#..####..#...###.#...#",
    "###.#.#.#.#.#.#.#.#.#.#####",
};

}  // namespace

UR_TEST(qrDecodeReadsAShareCode) {
  UR_EXPECT_TRUE(Reads(Draw(Encode(kShareCode), 3), kShareCode));
  // the size of a screenshot of the sheet's densest code
  UR_EXPECT_TRUE(Reads(Draw(Encode(kShareCode), 2), kShareCode));
  UR_EXPECT_TRUE(Reads(Draw(Encode("urx1:short"), 12), "urx1:short"));
}

// A pixbuf with an alpha channel, and one whose rows are padded.
UR_TEST(qrDecodeStepsOverAlphaAndRowPadding) {
  UR_EXPECT_TRUE(Reads(Draw(Encode(kShareCode), 3, 4), kShareCode));
  UR_EXPECT_TRUE(Reads(Draw(Encode(kShareCode), 3, 3, 5), kShareCode));
  UR_EXPECT_TRUE(Reads(Draw(Encode(kShareCode), 3, 4, 12), kShareCode));
}

UR_TEST(qrDecodeReadsARotatedOrInvertedCode) {
  Modules modules = Encode(kShareCode);
  for (int quarter = 1; quarter < 4; ++quarter) {
    modules = RotatedClockwise(modules);
    UR_EXPECT_TRUE(Reads(Draw(modules, 3), kShareCode));
  }
  UR_EXPECT_TRUE(Reads(Draw(Encode(kShareCode), 3, 4, 0, /*inverted=*/true), kShareCode));
}

UR_TEST(qrDecodeReadsACodeUnderItsCentredGlyph) {
  Image image = Draw(Encode(kShareCode), 3);
  CoverCentre(image);
  UR_EXPECT_TRUE(Reads(image, kShareCode));
}

UR_TEST(qrDecodeFindsNothingInAnImageWithoutACode) {
  UR_EXPECT_FALSE(Draw(Modules(20, std::string(20, '.')), 4).Decode().has_value());
  UR_EXPECT_FALSE(Draw(Modules(20, std::string(20, '#')), 4).Decode().has_value());
}

// From zxing-cpp 3.0 BarcodeFormat::QRCode is the whole QR symbology. A share
// code is a QR code, and an image of either of these has none.
UR_TEST(qrDecodeReadsNoMicroQrOrRmqrCode) {
  for (const int unit : {3, 6}) {
    UR_EXPECT_FALSE(Draw(kMicroQr, unit).Decode().has_value());
    UR_EXPECT_FALSE(Draw(kRmqr, unit).Decode().has_value());
  }
}

// The sheet reads an image file through DecodeQr and has no reader of its own,
// and a refusal of zxing-cpp's ends in "no QR code was found", not in an
// exception out of the file dialog's C callback.
UR_TEST(qrDecodeIsTheImportSheetsReader) {
  using namespace urnw::testing::wiring;
  const std::string sheet = ReadCode("ExtenderImportSheet.cpp");
  const std::string decode = FunctionBody(sheet, "std::optional<std::string> DecodeQrFromFile(");
  UR_EXPECT_TRUE(Before(decode, "try {\n    return qr_decode::DecodeQr(",
                        "} catch (const std::exception& e) {\n    g_warning(\"extender import: decode"));
  UR_EXPECT_FALSE(Contains(sheet, "ZXing"));
}
