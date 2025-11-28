#pragma once
#include <cstdint>
#include <cstdio>
#include <fstream>
#include <iostream>
#include <limits>
#include <sstream>
#include <vector>
using namespace std;

class Image {
 public:
  vector<uint8_t> rgb;
  vector<double> depth;
  int width, height;

  Image(int width, int height)
      : width(width),
        height(height),
        rgb(width * height * 3, 0),
        depth(width * height, numeric_limits<double>::infinity()) {}

  void setColor(int x, int y, uint8_t r, uint8_t g, uint8_t b, double d) {
    if (x < 0 || y < 0 || x >= width || y >= height) return;
    int idx = y * width + x;
    if (d < depth[idx]) {
      depth[idx] = d;
      int base = idx * 3;
      rgb[base + 0] = r;
      rgb[base + 1] = g;
      rgb[base + 2] = b;
    }
  }
  void writeBMP(const char* filename) {
    int rowSize = (3 * width + 3) & (~3);
    int pixelDataSize = rowSize * height;
    int fileSize = 54 + pixelDataSize;

    uint8_t header[54] = {};
    header[0] = 'B';
    header[1] = 'M';

    // file size (4 bytes little-endian)
    header[2] = (uint8_t)(fileSize & 0xFF);
    header[3] = (uint8_t)((fileSize >> 8) & 0xFF);
    header[4] = (uint8_t)((fileSize >> 16) & 0xFF);
    header[5] = (uint8_t)((fileSize >> 24) & 0xFF);

    header[10] = 54;  // pixel data offset
    header[14] = 40;  // DIB header size

    // width (4 bytes)
    header[18] = (uint8_t)(width & 0xFF);
    header[19] = (uint8_t)((width >> 8) & 0xFF);
    header[20] = (uint8_t)((width >> 16) & 0xFF);
    header[21] = (uint8_t)((width >> 24) & 0xFF);

    // height (4 bytes)
    header[22] = (uint8_t)(height & 0xFF);
    header[23] = (uint8_t)((height >> 8) & 0xFF);
    header[24] = (uint8_t)((height >> 16) & 0xFF);
    header[25] = (uint8_t)((height >> 24) & 0xFF);

    header[26] = 1;   // color planes
    header[28] = 24;  // bits per pixel

    ofstream f(filename, ios::binary);
    f.write((char*)header, 54);

    vector<uint8_t> row(rowSize);

    for (int y = height - 1; y >= 0; --y) {
      int base = y * width * 3;
      // fill row (B G R per pixel)
      for (int x = 0; x < width; ++x) {
        row[3 * x + 0] = rgb[base + 3 * x + 2];  // B
        row[3 * x + 1] = rgb[base + 3 * x + 1];  // G
        row[3 * x + 2] = rgb[base + 3 * x + 0];  // R
      }
      // pad bytes are already zero due to vector initialization
      f.write((char*)row.data(), rowSize);
    }
    f.close();
  }
};

class Video {
 public:
  Video(int w, int h, int fps, const char* filename) : width(w), height(h) {
    ostringstream oss;
    oss << "ffmpeg -y -f rawvideo -pix_fmt rgb24 -s " << width << "x" << height
        << " -r " << fps << " -i - -c:v libx264 -preset fast -crf 20 "
        << filename;
    string cmd = oss.str();

#ifdef _WIN32
    ff = _popen(cmd.c_str(), "wb");
#else
    ff = popen(cmd.c_str(), "w");
#endif
    if (!ff) throw runtime_error("Cannot start ffmpeg pipe");
  }

  ~Video() {
#ifdef _WIN32
    _pclose(ff);
#else
    pclose(ff);
#endif
  }

  bool add_frame(const Image& img) {
    size_t written = fwrite(img.rgb.data(), 1, img.rgb.size(), ff);
    return written == img.rgb.size();
  }

 private:
  int width, height;
  FILE* ff;
};
