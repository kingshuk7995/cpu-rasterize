
#include <algorithm>
#include <cassert>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <fstream>
#include <iostream>
#include <limits>
#include <sstream>
#include <string>
#include <tuple>
#include <vector>

#define TINYOBJLOADER_IMPLEMENTATION
#include "tiny_obj_loader.h"

#define STB_IMAGE_IMPLEMENTATION
#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>

#include "stb_image.h"

using namespace std;

class Image {
 public:
  vector<uint8_t> rgb;
  vector<double> depth;
  int width, height;

  Image(int width, int height)
      : rgb(vector<uint8_t>(width * height * 3, 0)),
        depth(
            vector<double>(width * height, numeric_limits<double>::infinity())),
        width(width),
        height(height) {}

  void setColor(int x, int y, uint8_t r, uint8_t g, uint8_t b, double _depth) {
    if (x < 0 || y < 0 || x >= width || y >= height) return;
    const int i = width * y + x;
    _depth *= -1;
    if (_depth < depth[i]) {
      rgb[3 * i] = r;
      rgb[3 * i + 1] = g;
      rgb[3 * i + 2] = b;
      depth[i] = _depth;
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
  Video(int _width, int _height, int fps, const char* filename)
      : width(_width), height(_height), ff(nullptr) {
    // build command portably
    std::ostringstream oss;
    oss << "ffmpeg -y -f rawvideo -pix_fmt rgb24 -s " << width << "x" << height
        << " -r " << fps << " -i - -c:v libx264 -preset fast -crf 20 "
        << filename;
    string cmd = oss.str();

#ifdef _WIN32
    ff = _popen(cmd.c_str(), "wb");
#else
    ff = popen(cmd.c_str(), "w");
#endif

    if (!ff) {
      throw std::runtime_error("Failed to open ffmpeg pipe");
    }
  }

  ~Video() {
    if (ff) {
#ifdef _WIN32
      _pclose(ff);
#else
      pclose(ff);
#endif
    }
  }

  bool add_frame(const Image& img) {
    if (width != img.width || height != img.height) {
      return false;
    }
    size_t written = fwrite(img.rgb.data(), 1, img.rgb.size(), ff);
    return written == img.rgb.size();
  }

 private:
  int width, height;
  FILE* ff;
};

struct Texture {
  int w = 0, h = 0, c = 0;
  vector<uint8_t> data;
  bool load(const string& path) {
    unsigned char* d = stbi_load(path.c_str(), &w, &h, &c, 3);
    if (!d) return false;
    c = 3;
    data.assign(d, d + (w * h * 3));
    stbi_image_free(d);
    return true;
  }
  glm::u8vec3 sample(float u, float v) const {
    if (w == 0 || h == 0) return glm::u8vec3(255, 255, 255);
    u = u - floor(u);
    v = v - floor(v);
    int x = std::clamp<int>(int(u * w), 0, w - 1);
    int y = std::clamp<int>(int(v * h), 0, h - 1);
    int idx = (y * w + x) * 3;
    return glm::u8vec3(data[idx], data[idx + 1], data[idx + 2]);
  }
};

struct Vtx {
  glm::vec3 pos_obj;
  glm::vec3 normal_obj;
  glm::vec2 uv;
};

glm::u8vec3 shade_pixel(const glm::dvec3& N, const glm::dvec3& V,
                        const glm::dvec3& Ldir, const glm::u8vec3& albedo_tex) {
  double ambient = 0.06;
  double diff = std::max(0.0, glm::dot(N, Ldir));
  double intensity = ambient + 0.94 * diff;
  glm::dvec3 col = glm::dvec3(albedo_tex) * intensity / 255.0;
  glm::u8vec3 out;
  out.r = (uint8_t)glm::clamp(col.r * 255.0, 0.0, 255.0);
  out.g = (uint8_t)glm::clamp(col.g * 255.0, 0.0, 255.0);
  out.b = (uint8_t)glm::clamp(col.b * 255.0, 0.0, 255.0);
  return out;
}

void draw_triangle(Image& img, const array<glm::dvec2, 3>& p_screen,
                   const array<double, 3>& clipW,
                   const array<double, 3>& viewDepth,
                   const array<glm::dvec3, 3>& normal_view,
                   const array<glm::dvec2, 3>& uv, const Texture& tex,
                   const glm::dvec3& lightDir_view) {
  auto edge = [](const glm::dvec2& a, const glm::dvec2& b,
                 const glm::dvec2& c) {
    return (c.x - a.x) * (b.y - a.y) - (c.y - a.y) * (b.x - a.x);
  };

  double area = edge(p_screen[0], p_screen[1], p_screen[2]);
  if (fabs(area) < 1e-12) return;
  if (area <= 0.0) return;

  array<double, 3> invW;
  array<glm::dvec3, 3> n_over_w;
  array<glm::dvec2, 3> uv_over_w;
  array<double, 3> depth_over_w;
  for (int i = 0; i < 3; i++) {
    invW[i] = 1.0 / clipW[i];
    n_over_w[i] = normal_view[i] * invW[i];
    uv_over_w[i] = uv[i] * invW[i];
    depth_over_w[i] = viewDepth[i] * invW[i];
  }

  int minX = std::max(
      0, (int)floor(std::min({p_screen[0].x, p_screen[1].x, p_screen[2].x})));
  int maxX = std::min(
      img.width - 1,
      (int)ceil(std::max({p_screen[0].x, p_screen[1].x, p_screen[2].x})));
  int minY = std::max(
      0, (int)floor(std::min({p_screen[0].y, p_screen[1].y, p_screen[2].y})));
  int maxY = std::min(
      img.height - 1,
      (int)ceil(std::max({p_screen[0].y, p_screen[1].y, p_screen[2].y})));

  for (int y = minY; y <= maxY; ++y) {
    for (int x = minX; x <= maxX; ++x) {
      glm::dvec2 P(x + 0.5, y + 0.5);
      double w0 = edge(p_screen[1], p_screen[2], P);
      double w1 = edge(p_screen[2], p_screen[0], P);
      double w2 = edge(p_screen[0], p_screen[1], P);

      if (!((w0 >= 0 && w1 >= 0 && w2 >= 0))) continue;

      w0 /= area;
      w1 /= area;
      w2 /= area;

      double invW_interp = w0 * invW[0] + w1 * invW[1] + w2 * invW[2];
      if (invW_interp <= 0.0) continue;

      double depth =
          (w0 * depth_over_w[0] + w1 * depth_over_w[1] + w2 * depth_over_w[2]) /
          invW_interp;

      glm::dvec3 N = (w0 * n_over_w[0] + w1 * n_over_w[1] + w2 * n_over_w[2]) /
                     invW_interp;
      N = glm::normalize(N);

      glm::dvec2 UV =
          (w0 * uv_over_w[0] + w1 * uv_over_w[1] + w2 * uv_over_w[2]) /
          invW_interp;

      glm::u8vec3 texcol = tex.sample((float)UV.x, (float)UV.y);

      glm::dvec3 V = glm::normalize(glm::dvec3(0.0, 0.0, 1.0));
      glm::dvec3 L = glm::normalize(lightDir_view);

      glm::u8vec3 out = shade_pixel(N, V, L, texcol);

      img.setColor(x, y, out.r, out.g, out.b, depth);
    }
  }
}

int main(int argc, char** argv) {
  if (argc < 3) {
    cout << "Usage: " << argv[0] << " model.obj texture.png\n";
    return 1;
  }
  string objfile = argv[1];
  string texfile = argv[2];

  tinyobj::attrib_t attrib;
  vector<tinyobj::shape_t> shapes;
  vector<tinyobj::material_t> materials;
  string warn, err;
  bool ret = tinyobj::LoadObj(&attrib, &shapes, &materials, &warn, &err,
                              objfile.c_str());
  if (!warn.empty()) cerr << "WARN: " << warn << endl;
  if (!err.empty()) cerr << "ERR: " << err << endl;
  if (!ret) {
    cerr << "Failed to load OBJ\n";
    return 1;
  }

  vector<Vtx> vertices;
  struct Tri {
    Vtx v0, v1, v2;
  };
  vector<Tri> tris;

  for (const auto& shape : shapes) {
    size_t index_offset = 0;
    for (size_t f = 0; f < shape.mesh.num_face_vertices.size(); ++f) {
      int fv = shape.mesh.num_face_vertices[f];
      if (fv != 3) {
        index_offset += fv;
        continue;
      }
      Tri t;
      for (int v = 0; v < 3; ++v) {
        tinyobj::index_t idx = shape.mesh.indices[index_offset + v];
        Vtx vert;
        vert.pos_obj = glm::vec3(attrib.vertices[3 * idx.vertex_index + 0],
                                 attrib.vertices[3 * idx.vertex_index + 1],
                                 attrib.vertices[3 * idx.vertex_index + 2]);
        if (idx.normal_index >= 0) {
          vert.normal_obj = glm::vec3(attrib.normals[3 * idx.normal_index + 0],
                                      attrib.normals[3 * idx.normal_index + 1],
                                      attrib.normals[3 * idx.normal_index + 2]);
        } else {
          vert.normal_obj = glm::vec3(0.0f, 0.0f, 0.0f);
        }
        if (idx.texcoord_index >= 0) {
          vert.uv = glm::vec2(attrib.texcoords[2 * idx.texcoord_index + 0],
                              attrib.texcoords[2 * idx.texcoord_index + 1]);
        } else {
          vert.uv = glm::vec2(0.0f, 0.0f);
        }
        if (v == 0) t.v0 = vert;
        if (v == 1) t.v1 = vert;
        if (v == 2) t.v2 = vert;
      }
      index_offset += fv;

      if (glm::length(t.v0.normal_obj) < 1e-6f ||
          glm::length(t.v1.normal_obj) < 1e-6f ||
          glm::length(t.v2.normal_obj) < 1e-6f) {
        glm::vec3 a = t.v1.pos_obj - t.v0.pos_obj;
        glm::vec3 b = t.v2.pos_obj - t.v0.pos_obj;
        glm::vec3 fn = glm::normalize(glm::cross(a, b));
        t.v0.normal_obj = fn;
        t.v1.normal_obj = fn;
        t.v2.normal_obj = fn;
      }
      tris.push_back(t);
    }
  }

  cerr << "Loaded triangles: " << tris.size() << endl;

  Texture tex;
  if (!tex.load(texfile)) {
    cerr << "Failed to load texture, continuing with white\n";
  } else {
    cerr << "Texture size: " << tex.w << "x" << tex.h << endl;
  }

  const int W = 800;
  const int H = 600;
  const int FPS = 30;
  const int FRAMES = 360;

  Video vd(W, H, FPS, "out.mp4");

  glm::vec3 camPos(0.0f, 0.0f, 3.0f);
  glm::vec3 camTarget(0.0f, 0.0f, 0.0f);
  glm::vec3 camUp(0.0f, 1.0f, 0.0f);
  glm::mat4 V = glm::lookAt(camPos, camTarget, camUp);
  float fov = glm::radians(60.0f);
  float aspect = (float)W / (float)H;
  float zn = 0.1f, zf = 100.0f;
  glm::mat4 P = glm::perspective(fov, aspect, zn, zf);

  glm::vec3 light_world = glm::normalize(glm::vec3(1.0f, 1.0f, 0.5f));
  glm::dvec3 light_view = glm::dvec3(glm::mat3(V) * glm::vec3(light_world));

  glm::vec3 centroid(0.0f);
  size_t totalV = 0;
  for (auto& t : tris) {
    centroid += t.v0.pos_obj + t.v1.pos_obj + t.v2.pos_obj;
    totalV += 3;
  }
  centroid /= (float)totalV;

  float maxDim = 0.0f;
  for (auto& t : tris) {
    auto checkp = [&](const glm::vec3& p) {
      maxDim = max(maxDim, max({fabs(p.x - centroid.x), fabs(p.y - centroid.y),
                                fabs(p.z - centroid.z)}));
    };
    checkp(t.v0.pos_obj);
    checkp(t.v1.pos_obj);
    checkp(t.v2.pos_obj);
  }
  float scale = 1.0f / (maxDim + 1e-6f);
  glm::vec3 axis = glm::normalize(glm::vec3(1.0f, 0.0f, 1.0f));

  for (int fi = 0; fi < FRAMES; ++fi) {
    Image frame(W, H);

    float angleDeg = fi * 360.0f / FRAMES;
    float angleRad = glm::radians(angleDeg);

    glm::mat4 M = glm::mat4(1.0f);
    M = glm::translate(M, -centroid);
    M = glm::scale(M, glm::vec3(scale));
    M = glm::rotate(M, angleRad, axis);
    M = glm::translate(M, centroid);

    glm::mat4 MV = V * M;
    glm::mat4 MVP = P * MV;
    glm::mat3 normalMat = glm::inverse(glm::transpose(glm::mat3(MV)));

    for (const auto& t : tris) {
      array<glm::vec4, 3> pos_clip;
      array<glm::dvec2, 3> p_screen;
      array<double, 3> clipW;
      array<double, 3> viewDepth;
      array<glm::dvec3, 3> n_view;
      array<glm::dvec2, 3> uv;

      Vtx vlist[3] = {t.v0, t.v1, t.v2};

      bool skip = false;
      for (int i = 0; i < 3; i++) {
        glm::vec4 pos_obj4 = glm::vec4(vlist[i].pos_obj, 1.0f);
        glm::vec4 pos_view4 = MV * pos_obj4;
        double depth_v = -pos_view4.z;
        glm::vec4 clip = MVP * pos_obj4;
        pos_clip[i] = clip;
        clipW[i] = clip.w;
        viewDepth[i] = depth_v;
        if (clip.w <= 0.0f) {
          skip = true;
          break;
        }
        glm::vec3 nv = normalMat * vlist[i].normal_obj;
        n_view[i] = glm::dvec3(glm::normalize(nv));
        uv[i] = vlist[i].uv;
        glm::dvec3 ndc = glm::dvec3(clip) / (double)clip.w;
        double x = (ndc.x * 0.5 + 0.5) * (double)W;
        double y = (ndc.y * 0.5 + 0.5) * (double)H;
        p_screen[i] = glm::dvec2(x, y);
      }
      if (skip) continue;

      draw_triangle(frame, p_screen, clipW, viewDepth, n_view, uv, tex,
                    glm::dvec3(light_view));
    }

    if (!vd.add_frame(frame)) {
      cerr << "Failed to write frame " << fi << endl;
      return 1;
    }

    if (fi % 30 == 0) cerr << "Frame " << fi << "/" << FRAMES << "\n";
  }

  cerr << "Done. out.mp4 created\n";
  return 0;
}
