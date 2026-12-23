#include "tfu_anim.h"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace tfu {

namespace {

template <class T> T Hole(const std::vector<uint8_t>& d, size_t p) {
    T v{};
    if (p + sizeof(T) <= d.size()) std::memcpy(&v, &d[p], sizeof v);
    return v;
}

struct BitLeser {
    const std::vector<uint8_t>& d;
    size_t bit;
    BitLeser(const std::vector<uint8_t>& daten, size_t byte) : d(daten), bit(byte * 8) {}
    uint32_t Lies(int n) {
        uint32_t v = 0;
        for (int i = 0; i < n; ++i) {
            const size_t b = bit >> 3;
            const uint32_t x = (b < d.size()) ? ((d[b] >> (7 - (bit & 7))) & 1u) : 0u;
            v = (v << 1) | x;
            ++bit;
        }
        return v;
    }
};

void Kanaele(int nibble, int out[3], int& n) {
    n = 0;
    for (int j = 0; j < 3; ++j) if (nibble & (4 >> j)) out[n++] = j;
}

void MitW(float* q) {
    const float w2 = 1.0f - (q[0] * q[0] + q[1] * q[1] + q[2] * q[2]);
    q[3] = w2 > 0.0f ? std::sqrt(w2) : 0.0f;
}

bool Dekodiere(const std::vector<uint8_t>& d, size_t o, AnimSpur& s, std::string& fehler) {
    const int rn = s.f0 >> 4, tn = s.f0 & 15;
    const int enc = s.f1 & 0x3c;
    const size_t nk = s.keys.size();
    s.hatT = (s.f1 & 1) != 0;
    s.hatR = (s.f1 & 2) != 0;
    if (s.hatT) s.t.assign(nk * 3, 0.0f);
    if (s.hatR) s.r.assign(nk * 4, 0.0f);
    size_t p = o;
    if (enc == 0x3c) {
        int tch[3], rch[3], ntc = 0, nrc = 0;
        int16_t tc[3] = {}, rc[3] = {};
        uint8_t tb[3] = {}, rb[3] = {};
        float skal = 0.0f;
        if (s.hatT) {
            skal = Hole<float>(d, p) / 32767.0f;
            p += 4;
            Kanaele(tn, tch, ntc);
            for (int j = 0; j < ntc; ++j) { tc[j] = Hole<int16_t>(d, p); p += 2; }
            for (int j = 0; j < ntc; ++j) tb[j] = (p < d.size()) ? d[p++] : 0;
        }
        if (s.hatR) {
            Kanaele(rn, rch, nrc);
            for (int j = 0; j < nrc; ++j) { rc[j] = Hole<int16_t>(d, p); p += 2; }
            for (int j = 0; j < nrc; ++j) rb[j] = (p < d.size()) ? d[p++] : 0;
        }
        for (int j = 0; j < 3; ++j) if (tb[j] > 31 || rb[j] > 31) { fehler = "bit width out of range"; return false; }
        BitLeser br(d, p);
        for (size_t k = 0; k < nk; ++k) {
            for (int j = 0; j < ntc; ++j) {
                const int n = tb[j];
                const int v = tc[j] + (n ? static_cast<int>(br.Lies(n)) - (1 << (n - 1)) : 0);
                s.t[k * 3 + static_cast<size_t>(tch[j])] = static_cast<float>(v) * skal;
            }
            if (s.hatR) {
                float* q = &s.r[k * 4];
                for (int j = 0; j < nrc; ++j) {
                    const int n = rb[j];
                    const int v = rc[j] + (n ? static_cast<int>(br.Lies(n)) - (1 << (n - 1)) : 0);
                    q[rch[j]] = static_cast<float>(v) / 32767.0f;
                }
                MitW(q);
            }
        }
        if ((br.bit + 7) / 8 > d.size()) { fehler = "track data overrun"; return false; }
    } else if (enc == 0x28) {
        int tch[3], rch[3], ntc = 0, nrc = 0;
        if (s.hatT) Kanaele(tn, tch, ntc);
        if (s.hatR) Kanaele(rn, rch, nrc);
        if (p + nk * static_cast<size_t>(ntc + nrc) * 4 > d.size()) { fehler = "track data overrun"; return false; }
        for (size_t k = 0; k < nk; ++k) {
            for (int j = 0; j < ntc; ++j) { s.t[k * 3 + static_cast<size_t>(tch[j])] = Hole<float>(d, p); p += 4; }
            if (s.hatR) {
                float* q = &s.r[k * 4];
                for (int j = 0; j < nrc; ++j) { q[rch[j]] = Hole<float>(d, p); p += 4; }
                MitW(q);
            }
        }
    } else {
        // Typen 8-15: Maske 1xyz, Floats nur fuer die gesetzten Kanaele (fehlende = 0).
        // TFU2 nutzt fuer die Translation nur 15 (xyz), TFU1 auch Rotationen
        // mit Teilmasken (Fahrzeuge, Zwischensequenzen).
        int tch[3], rch[3], ntc = 0, nrc = 0;
        if (tn & 8) Kanaele(tn, tch, ntc);
        if (rn & 8) Kanaele(rn, rch, nrc);
        float skal = 0.0f;
        if (s.hatT && tn == 2) { skal = Hole<float>(d, p) / 32767.0f; p += 4; }
        for (size_t k = 0; k < nk; ++k) {
            if (s.hatT) {
                float* t = &s.t[k * 3];
                if (tn == 1) { for (int j = 0; j < 3; ++j) t[j] = Hole<float>(d, p + 4u * static_cast<size_t>(j)); p += 16; }
                else if (tn == 2) { for (int j = 0; j < 3; ++j) t[j] = Hole<int16_t>(d, p + 2u * static_cast<size_t>(j)) * skal; p += 6; }
                else if (tn & 8) { for (int j = 0; j < ntc; ++j) { t[tch[j]] = Hole<float>(d, p); p += 4; } }
                else { fehler = "unknown translation type " + std::to_string(tn); return false; }
            }
            if (s.hatR) {
                float* q = &s.r[k * 4];
                if (rn == 1) { for (int j = 0; j < 4; ++j) q[j] = Hole<float>(d, p + 4u * static_cast<size_t>(j)); p += 16; }
                else if (rn == 2) { for (int j = 0; j < 4; ++j) q[j] = Hole<int16_t>(d, p + 2u * static_cast<size_t>(j)) / 32767.0f; p += 8; }
                else if (rn == 3) { for (int j = 0; j < 3; ++j) q[j] = Hole<int16_t>(d, p + 2u * static_cast<size_t>(j)) / 32767.0f; MitW(q); p += 6; }
                else if (rn & 8) { for (int j = 0; j < nrc; ++j) { q[rch[j]] = Hole<float>(d, p); p += 4; } MitW(q); }
                else { fehler = "unknown rotation type " + std::to_string(rn); return false; }
                const float l = std::sqrt(q[0] * q[0] + q[1] * q[1] + q[2] * q[2] + q[3] * q[3]);
                if (l > 1e-6f) for (int j = 0; j < 4; ++j) q[j] /= l;
            }
        }
        if (p > d.size()) { fehler = "track data overrun"; return false; }
    }
    return true;
}

} // namespace

bool AnimClip::Lies(const std::vector<uint8_t>& d, std::string& fehler) {
    spuren.clear();
    size_t mi = std::string::npos;
    for (size_t i = 0; i + 4 <= d.size() && i < 4096; ++i) {
        if (d[i] == 'm' && d[i + 1] == 'i' && d[i + 2] == 'n' && d[i + 3] == 'a') { mi = i; break; }
    }
    if (mi == std::string::npos || mi + 0x40 > d.size()) { fehler = "no 'mina' block - not an animation"; return false; }
    const size_t basis = mi + 0x40;
    const uint32_t n = Hole<uint32_t>(d, mi + 0x14);
    dauer = Hole<float>(d, mi + 0x18);
    const size_t tabelle = basis + Hole<uint32_t>(d, mi + 0x30);
    const size_t zeiten = basis + Hole<uint32_t>(d, mi + 0x34);
    if (n > 4096 || tabelle + static_cast<size_t>(n) * 16 > d.size()) { fehler = "track table out of range"; return false; }
    bilder = static_cast<int>(std::lround(dauer * 30.0f)) + 1;
    spuren.resize(n);
    for (uint32_t i = 0; i < n; ++i) {
        AnimSpur& s = spuren[i];
        const size_t e = tabelle + static_cast<size_t>(i) * 16;
        s.crc = Hole<uint32_t>(d, e);
        const uint32_t kv = Hole<uint32_t>(d, e + 4);
        const uint32_t dv = Hole<uint32_t>(d, e + 8);
        const uint16_t nk = Hole<uint16_t>(d, e + 12);
        s.f0 = d[e + 14];
        s.f1 = d[e + 15];
        s.keys.resize(nk);
        const bool kurz = (s.f1 & 0x40) != 0;
        const size_t kp = zeiten + kv;
        if (kp + static_cast<size_t>(nk) * (kurz ? 1 : 2) > d.size()) { fehler = "key times out of range"; return false; }
        for (uint16_t k = 0; k < nk; ++k) s.keys[k] = kurz ? d[kp + k] : Hole<uint16_t>(d, kp + 2u * k);
        if (!Dekodiere(d, basis + dv, s, fehler)) {
            fehler = "track " + std::to_string(i) + ": " + fehler;
            return false;
        }
    }
    return true;
}

namespace {

struct Lage { double m[16]; };

Lage Mal(const Lage& a, const Lage& b) {
    Lage r;
    for (int i = 0; i < 4; ++i)
        for (int j = 0; j < 4; ++j) {
            double s = 0.0;
            for (int k = 0; k < 4; ++k) s += a.m[i * 4 + k] * b.m[k * 4 + j];
            r.m[i * 4 + j] = s;
        }
    return r;
}

// Umkehrung einer starren Lage (Drehung + Verschiebung)
Lage Umkehr(const Lage& a) {
    Lage r = {};
    for (int i = 0; i < 3; ++i) for (int j = 0; j < 3; ++j) r.m[i * 4 + j] = a.m[j * 4 + i];
    for (int j = 0; j < 3; ++j) r.m[12 + j] = -(a.m[12] * r.m[j] + a.m[13] * r.m[4 + j] + a.m[14] * r.m[8 + j]);
    r.m[15] = 1.0;
    return r;
}

Lage AusFeld(const float f[16]) {
    Lage r;
    for (int i = 0; i < 16; ++i) r.m[i] = f[i];
    r.m[3] = r.m[7] = r.m[11] = 0.0;
    r.m[15] = 1.0;
    return r;
}

// Zeilen = Spalten der ueblichen Rotationsmatrix (wie BasePoseMatrices)
void DrehungInLage(const double q[4], Lage& l) {
    const double x = q[0], y = q[1], z = q[2], w = q[3];
    l.m[0] = 1 - 2 * (y * y + z * z); l.m[1] = 2 * (x * y + z * w); l.m[2] = 2 * (x * z - y * w);
    l.m[4] = 2 * (x * y - z * w); l.m[5] = 1 - 2 * (x * x + z * z); l.m[6] = 2 * (y * z + x * w);
    l.m[8] = 2 * (x * z + y * w); l.m[9] = 2 * (y * z - x * w); l.m[10] = 1 - 2 * (x * x + y * y);
}

void DrehungAusLage(const Lage& l, float aus[4]) {
    const double a = l.m[0], b = l.m[5], c = l.m[10];
    double q[4];
    if (a + b + c > 0.0) {
        const double s = std::sqrt(a + b + c + 1.0) * 2.0;
        q[3] = 0.25 * s; q[0] = (l.m[6] - l.m[9]) / s; q[1] = (l.m[8] - l.m[2]) / s; q[2] = (l.m[1] - l.m[4]) / s;
    } else if (a > b && a > c) {
        const double s = std::sqrt(1.0 + a - b - c) * 2.0;
        q[3] = (l.m[6] - l.m[9]) / s; q[0] = 0.25 * s; q[1] = (l.m[1] + l.m[4]) / s; q[2] = (l.m[8] + l.m[2]) / s;
    } else if (b > c) {
        const double s = std::sqrt(1.0 + b - a - c) * 2.0;
        q[3] = (l.m[8] - l.m[2]) / s; q[0] = (l.m[1] + l.m[4]) / s; q[1] = 0.25 * s; q[2] = (l.m[6] + l.m[9]) / s;
    } else {
        const double s = std::sqrt(1.0 + c - a - b) * 2.0;
        q[3] = (l.m[1] - l.m[4]) / s; q[0] = (l.m[8] + l.m[2]) / s; q[1] = (l.m[6] + l.m[9]) / s; q[2] = 0.25 * s;
    }
    const double n = std::sqrt(q[0] * q[0] + q[1] * q[1] + q[2] * q[2] + q[3] * q[3]);
    for (int i = 0; i < 4; ++i) aus[i] = static_cast<float>(n > 1e-12 ? q[i] / n : (i == 3 ? 1.0 : 0.0));
}

// Lokale Lage einer Spur bei Bild b (zwischen den Keys wie in Max: gerade / Kugelbogen).
Lage SpurBei(const AnimSpur& s, const Lage& ruhe, int b) {
    Lage l = ruhe;
    const size_t n = s.keys.size();
    size_t k1 = 0;
    while (k1 < n && s.keys[k1] <= b) ++k1;
    const size_t k0 = k1 ? k1 - 1 : 0;
    if (k1 >= n) k1 = n - 1;
    const double u = (k1 > k0 && b > s.keys[k0]) ? static_cast<double>(b - s.keys[k0]) / (s.keys[k1] - s.keys[k0]) : 0.0;
    if (s.hatR) {
        double p[4], q[4], d = 0.0;
        for (size_t j = 0; j < 4; ++j) { p[j] = s.r[k0 * 4 + j]; q[j] = s.r[k1 * 4 + j]; d += p[j] * q[j]; }
        if (d < 0.0) { d = -d; for (double& x : q) x = -x; }
        double a = 1.0 - u, e = u;
        if (d < 0.9995) {
            const double w = std::acos(d), si = std::sin(w);
            a = std::sin((1.0 - u) * w) / si;
            e = std::sin(u * w) / si;
        }
        double r[4], len = 0.0;
        for (int j = 0; j < 4; ++j) { r[j] = p[j] * a + q[j] * e; len += r[j] * r[j]; }
        len = std::sqrt(len);
        if (len > 1e-9) for (double& x : r) x /= len;
        DrehungInLage(r, l);
    }
    if (s.hatT) for (size_t j = 0; j < 3; ++j) l.m[12 + j] = s.t[k0 * 3 + j] * (1.0 - u) + s.t[k1 * 3 + j] * u;
    return l;
}

} // namespace

bool HilfsspurenAnHuefte(const AnimClip& c) {
    const uint32_t kGewicht[2] = { 0xbb4ce2e6u, 0x8cc2ac77u };     // lUpperLegWeight[0], rUpperLegWeight[0]
    for (const AnimSpur& s : c.spuren) {
        if ((s.crc != kGewicht[0] && s.crc != kGewicht[1]) || !s.hatT || s.keys.empty()) continue;
        return s.t[0] * s.t[0] + s.t[1] * s.t[1] + s.t[2] * s.t[2] > 0.06f * 0.06f;
    }
    return false;
}

bool HilfsspurAnsBein(AnimClip& c, uint32_t crcHilf, uint32_t crcBein, const float ruheHilf[16], const float ruheBein[16]) {
    AnimSpur* hilf = nullptr;
    const AnimSpur* bein = nullptr;
    for (AnimSpur& s : c.spuren) {
        if (s.keys.empty()) continue;
        if (s.crc == crcHilf) hilf = &s;
        else if (s.crc == crcBein) bein = &s;
    }
    if (hilf == nullptr) return false;
    const Lage amBein = AusFeld(ruheHilf), beinRuhe = AusFeld(ruheBein);
    const Lage anHuefte = Mal(amBein, beinRuhe);
    // Keys beider Spuren: die Lage am Bein aendert sich auch, wenn sich nur das Bein dreht.
    std::vector<uint16_t> keys = hilf->keys;
    if (bein != nullptr) {
        keys.insert(keys.end(), bein->keys.begin(), bein->keys.end());
        std::sort(keys.begin(), keys.end());
        keys.erase(std::unique(keys.begin(), keys.end()), keys.end());
    }
    AnimSpur neu;
    neu.crc = hilf->crc;
    neu.f0 = hilf->f0;
    neu.f1 = hilf->f1;
    neu.hatT = neu.hatR = true;
    neu.keys = keys;
    neu.t.resize(keys.size() * 3);
    neu.r.resize(keys.size() * 4);
    for (size_t k = 0; k < keys.size(); ++k) {
        const Lage b = bein != nullptr ? SpurBei(*bein, beinRuhe, keys[k]) : beinRuhe;
        const Lage l = Mal(SpurBei(*hilf, anHuefte, keys[k]), Umkehr(b));
        for (size_t j = 0; j < 3; ++j) neu.t[k * 3 + j] = static_cast<float>(l.m[12 + j]);
        DrehungAusLage(l, &neu.r[k * 4]);
    }
    *hilf = std::move(neu);
    return true;
}

} // namespace tfu
