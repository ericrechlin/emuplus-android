// SPDX-License-Identifier: GPL-2.0-or-later
// The animated HP 82240B of PrinterPaperView: the face, carriage and paper compositor of the other
// files here (from HP82240B+, as emu-web uses them), painting into an Android bitmap. The printed dots
// come from the bitmap of the Java PrinterSimulator. All calls are made on the UI thread.
#include <android/bitmap.h>
#include <jni.h>
#include <cstring>
#include <memory>
#include <string>
#include <vector>
#include "PrinterInk.h"
#include "PrinterPaper.h"

namespace {
struct Renderer {
    printer::Face face;
    printer::PrintMotion motion;
    CGraph graph;
    std::vector<uint32_t> composed;
};

Renderer *at(jlong handle) { return reinterpret_cast<Renderer *>(handle); }

std::string bytes(JNIEnv *env, jbyteArray array) {
    std::string out(env->GetArrayLength(array), '\0');
    env->GetByteArrayRegion(array, 0, out.size(), reinterpret_cast<jbyte *>(&out[0]));
    return out;
}
}

#define NATIVE(type, name) extern "C" JNIEXPORT type JNICALL Java_org_emulator_calculator_PrinterRenderer_##name

NATIVE(jlong, create)(JNIEnv *env, jclass, jbyteArray body, jbyteArray head) {
    std::unique_ptr<Renderer> r(new Renderer);
    const std::string b = bytes(env, body), h = bytes(env, head);
    char error[160] = "";
    if (!r->face.load(b.data(), b.size(), h.data(), h.size(), error, sizeof error)) return 0;
    return reinterpret_cast<jlong>(r.release());
}

NATIVE(void, destroy)(JNIEnv *, jclass, jlong handle) { delete at(handle); }

/** Takes the dot rows [from, to) of the paper bitmap (one pixel per dot, white is blank). */
NATIVE(void, ink)(JNIEnv *env, jclass, jlong handle, jobject paper, jint from, jint to) {
    AndroidBitmapInfo info;
    void *pixels;
    if (AndroidBitmap_getInfo(env, paper, &info) || info.format != ANDROID_BITMAP_FORMAT_RGBA_8888
            || int(info.width) != CGraph::columns || AndroidBitmap_lockPixels(env, paper, &pixels)) return;
    CGraph &g = at(handle)->graph;
    const int end = std::min<int>({to, int(info.height), CGraph::maxRows});
    for (int y = std::max<int>(from, 0); y < end; ++y) {
        const uint32_t *row = reinterpret_cast<const uint32_t *>(static_cast<char *>(pixels) + size_t(y) * info.stride);
        for (int x = 0; x < CGraph::columns; ++x) g.ink[y * CGraph::columns + x] = row[x] != 0xffffffffu;
    }
    AndroidBitmap_unlockPixels(env, paper);
}

/** Moves the head; true while it still has something to do. completed and pending are the printer's row and column. */
NATIVE(jboolean, tick)(JNIEnv *, jclass, jlong handle, jdouble ms, jint completed, jint pending, jboolean reset) {
    Renderer *r = at(handle);
    r->graph.rows = std::clamp(completed + (pending ? printer::bandRows : 0), 0, CGraph::maxRows);
    // PrintMotion uses coordinates that include the blank leader.
    if (r->graph.rows) completed += printer::bandRows;
    if (reset) {
        r->motion.restore(completed, pending);
        return JNI_FALSE;
    }
    return r->motion.tick(ms, completed, pending);
}

/** Paints the printer at the size of target; returns the top and bottom of the visible paper. */
NATIVE(jintArray, paint)(JNIEnv *env, jclass, jlong handle, jobject target, jboolean on, jdouble position, jint scroll) {
    Renderer *r = at(handle);
    AndroidBitmapInfo info;
    if (AndroidBitmap_getInfo(env, target, &info) || info.format != ANDROID_BITMAP_FORMAT_RGBA_8888
            || info.width < 2 || info.height < 4 || info.width > 3986 || info.height > 8192) return nullptr;
    const printer::Frame frame{int(info.width), int(info.height)};
    if (!r->face.prepare(frame, on, position)) return nullptr;
    r->composed.resize(size_t(frame.w) * frame.h);
    printer::compose(frame, r->face, r->composed.data(), {0, 0, frame.w, frame.h}, r->graph, r->motion.pass, scroll);
    void *pixels;
    if (AndroidBitmap_lockPixels(env, target, &pixels)) return nullptr;
    for (int y = 0; y < frame.h; ++y) {
        uint32_t *to = reinterpret_cast<uint32_t *>(static_cast<char *>(pixels) + size_t(y) * info.stride);
        const uint32_t *from = r->composed.data() + size_t(y) * frame.w;
        // premultiplied ARGB to Android's R,G,B,A bytes
        for (int x = 0; x < frame.w; ++x)
            to[x] = (from[x] & 0xff00ff00u) | ((from[x] >> 16) & 0xff) | ((from[x] & 0xff) << 16);
    }
    AndroidBitmap_unlockPixels(env, target);
    const RECT paper = printer::paperBounds(frame, r->motion.pass, scroll);
    const jint bounds[2] = {jint(paper.top), jint(paper.bottom)};
    jintArray result = env->NewIntArray(2);
    if (result) env->SetIntArrayRegion(result, 0, 2, bounds);
    return result;
}
