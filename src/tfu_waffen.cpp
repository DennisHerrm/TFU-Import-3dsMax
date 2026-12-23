#include "tfu_waffen.h"

#include <algorithm>
#include <charconv>
#include <cmath>
#include <map>
#include <set>

namespace tfu {

namespace {

std::string LiesText(const Pakete& p, const std::string& pfad) {
    std::vector<uint8_t> roh;
    std::string f;
    if (pfad.empty() || !p.Lies(pfad, roh, f)) return std::string();
    std::string t(roh.begin(), roh.end());
    size_t a = 0;
    while ((a = t.find("<!--", a)) != std::string::npos) {
        const size_t e = t.find("-->", a + 4);
        t.erase(a, (e == std::string::npos ? t.size() : e + 3) - a);
    }
    return t;
}

std::string Erster(const std::string& text, const char* tag) {
    for (const std::string& w : XmlWerte(text, tag)) if (!w.empty()) return w;
    return std::string();
}

// Bloecke <tag ...> ... </tag>; XmlWerte kennt nur Tags ohne Attribute.
std::vector<std::string> Bloecke(const std::string& text, const std::string& tag) {
    std::vector<std::string> aus;
    const std::string auf = "<" + tag, zu = "</" + tag + ">";
    size_t p = 0;
    while ((p = text.find(auf, p)) != std::string::npos) {
        const size_t n = p + auf.size();
        if (n >= text.size() || (text[n] != '>' && text[n] != ' ' && text[n] != '\t' && text[n] != '\r' && text[n] != '\n')) { p = n; continue; }
        const size_t a = text.find('>', n);
        if (a == std::string::npos) break;
        if (text[a - 1] == '/') { p = a; continue; }
        const size_t e = text.find(zu, a);
        if (e == std::string::npos) break;
        aus.push_back(text.substr(a + 1, e - a - 1));
        p = e + zu.size();
    }
    return aus;
}

// Zahlen mit Punkt - strtod folgt in Max der Regionseinstellung.
float Zahl(const std::string& s) {
    double d = 0.0;
    std::from_chars(s.data(), s.data() + s.size(), d);
    return static_cast<float>(d);
}

// "x,y,z"; fehlende Glieder bleiben 0 (das Spiel kuerzt "0,0,0" zu "0").
void Drei(const std::string& s, float v[3]) {
    const char* q = s.data();
    const char* e = q + s.size();
    for (int i = 0; i < 3 && q < e; ++i) {
        double d = 0.0;
        const auto r = std::from_chars(q, e, d);
        if (r.ec != std::errc()) return;
        v[i] = static_cast<float>(d);
        q = r.ptr;
        while (q < e && (*q == ',' || *q == ' ')) ++q;
    }
}

// Pfade stehen meist voll da, Basis-Actors nur mit dem Dateinamen.
struct Suche {
    const Pakete& p;
    std::map<std::string, std::string> nachBlatt;
    explicit Suche(const Pakete& pp) : p(pp) {
        for (const PakEintrag& e : p.Eintraege())
            if (EndetMit(e.name, ".xml")) nachBlatt.emplace(Klein(Blatt(e.name)), e.name);
    }
    std::string Finde(const std::string& pfad) const {
        if (pfad.empty()) return std::string();
        if (const PakEintrag* e = p.Finde(pfad)) return e->name;
        const auto it = nachBlatt.find(Klein(Blatt(pfad)));
        return it == nachBlatt.end() ? std::string() : it->second;
    }
};

struct Farbe { const char* name; float rgb[3]; };
const Farbe kFarben[] = {
    { "red", { 1.0f, 0.10f, 0.08f } },    { "blue", { 0.15f, 0.40f, 1.0f } },  { "green", { 0.15f, 1.0f, 0.20f } },
    { "orange", { 1.0f, 0.55f, 0.05f } }, { "yellow", { 1.0f, 0.90f, 0.15f } }, { "purple", { 0.65f, 0.20f, 1.0f } },
    { "white", { 0.90f, 0.92f, 1.0f } },
};

bool FarbeAus(const std::string& text, WaffeEintrag& w) {
    const std::string k = Klein(text);
    for (const Farbe& f : kFarben) {
        if (k.find(f.name) == std::string::npos) continue;
        for (int i = 0; i < 3; ++i) w.farbe[i] = f.rgb[i];
        w.farbName = f.name;
        return true;
    }
    return false;
}

struct Marker { std::string name, knochen; float pos[3] = { 0, 0, 0 }; float dreh[3] = { 0, 0, 0 }; float breite = 0.0f; };

std::vector<Marker> MarkerAus(const std::string& actorText) {
    std::vector<Marker> aus;
    for (const std::string& alle : Bloecke(actorText, "mpMarkers")) {
        for (const char* tag : { "XformDef", "MotionTrailMarkerDef", "MarkerSpec" }) {
            for (const std::string& b : Bloecke(alle, tag)) {
                Marker m;
                m.name = Erster(b, "mMarkerName");
                m.knochen = Erster(b, "mBoneName");
                Drei(Erster(b, "mPosition"), m.pos);
                Drei(Erster(b, "mOrientation"), m.dreh);
                m.breite = Zahl(Erster(b, "mTrailWidth"));
                aus.push_back(m);
            }
        }
    }
    return aus;
}

// Drehung eines Markers: X, dann Y, dann Z (Grad); Zeilen = gedrehte Achsen.
void MarkerDrehung(const float g[3], double z[3][3]) {
    const double kr = 3.14159265358979323846 / 180.0;
    const double cx = std::cos(g[0] * kr), sx = std::sin(g[0] * kr);
    const double cy = std::cos(g[1] * kr), sy = std::sin(g[1] * kr);
    const double cz = std::cos(g[2] * kr), sz = std::sin(g[2] * kr);
    for (int a = 0; a < 3; ++a) {
        const double v[3] = { a == 0 ? 1.0 : 0.0, a == 1 ? 1.0 : 0.0, a == 2 ? 1.0 : 0.0 };
        const double t[3] = { v[0], cx * v[1] - sx * v[2], sx * v[1] + cx * v[2] };
        const double u[3] = { cy * t[0] + sy * t[2], t[1], -sy * t[0] + cy * t[2] };
        z[a][0] = cz * u[0] - sz * u[1];
        z[a][1] = sz * u[0] + cz * u[1];
        z[a][2] = u[2];
    }
}

} // namespace

FigurEintrag AlsFigur(const Pakete& p, const WaffeEintrag& w) {
    FigurEintrag f;
    f.gto = w.gto;
    f.name = OhneEndung(Blatt(w.gto));
    const size_t s = w.gto.find_last_of('/');
    f.ordner = s == std::string::npos ? std::string() : w.gto.substr(0, s);
    f.actor = w.actor;
    f.actors.push_back(w.actor);
    f.spiel = p.Spiel();
    return f;
}

std::vector<WaffeEintrag> WaffenDer(const Pakete& p, const FigurEintrag& f, std::vector<std::string>* protokoll) {
    std::vector<WaffeEintrag> aus;
    if (!f.skelett || f.actors.empty()) return aus;
    const Suche suche(p);
    auto sage = [&](const std::string& s) { if (protokoll != nullptr) protokoll->push_back(s); };

    struct Roh { std::string name, actor, knochen, quelle; bool schwert = false; };
    auto ausTfu1 = [&](const std::string& text, const std::string& quelle, std::vector<Roh>& l) {
        const std::string standard = Klein(Erster(text, "mDefaultWeapon"));
        std::vector<Roh> hier;
        for (const std::string& b : Bloecke(text, "ActorWeaponDef")) {
            Roh r;
            r.name = Erster(b, "mWeaponName");
            r.actor = Erster(b, "mWeaponActorFile");
            r.knochen = Erster(b, "mWeaponEquipBone");
            r.quelle = quelle;
            if (!r.actor.empty()) hier.push_back(r);
        }
        std::stable_sort(hier.begin(), hier.end(), [&](const Roh& a, const Roh& b) {
            return !standard.empty() && Klein(a.name) == standard && Klein(b.name) != standard;
        });
        l.insert(l.end(), hier.begin(), hier.end());
    };

    // Reihenfolge der Actors: erst die eigenen der Figur (gleicher Name), dann andere
    // Figuren mit diesem Modell, zuletzt die Kostueme des Spielers. Gibt es einen
    // eigenen Actor, zaehlen nur die eigenen - auch wenn sie keine Waffe haben.
    const std::string figur = Klein(f.name);
    auto istKostuem = [&](std::string a) {
        std::set<std::string> gesehen;
        while (!a.empty() && gesehen.size() < 8 && gesehen.insert(Klein(a)).second) {
            if (Klein(Blatt(a)) == "playerbase.actor.xml") return true;
            const std::string text = LiesText(p, a);
            if (!Erster(text, "Jedi_LightSaber_Hilt_Actor").empty()) return true;
            a = suche.Finde(Erster(text, "mKeyBaseActor"));
        }
        return false;
    };
    std::vector<std::string> start, andere, kostueme;
    bool eigener = false;
    for (const std::string& a : f.actors) {
        std::string n = Klein(Blatt(a));
        n = n.substr(0, n.find('.'));
        if (istKostuem(a)) { kostueme.push_back(a); continue; }
        const bool gleich = !n.empty() && (n == figur || (figur.size() > n.size() + 2 && figur.size() <= n.size() + 5 &&
                                                          figur.compare(figur.size() - n.size(), n.size(), n) == 0 &&
                                                          figur[figur.size() - n.size() - 1] == '_'));
        if (gleich) { start.insert(start.begin(), a); eigener = true; }
        else andere.push_back(a);
    }
    if (!eigener) {
        start.insert(start.end(), andere.begin(), andere.end());
        start.insert(start.end(), kostueme.begin(), kostueme.end());
    }

    std::vector<Roh> roh;
    std::string traeger;                     // der Actor, dessen Waffen gelten
    for (const std::string& a0 : start) {
        std::string a = a0;
        std::set<std::string> gesehen;
        std::vector<Roh> gefunden;
        std::string dual;
        while (!a.empty() && gesehen.size() < 8 && gesehen.insert(Klein(a)).second) {
            const std::string text = LiesText(p, a);
            if (dual.empty()) dual = Erster(text, "Jedi_LightSaber_Dual_Saber");
            if (gefunden.empty()) {
                const std::string griff = Erster(text, "Jedi_LightSaber_Hilt_Actor");
                if (!griff.empty()) {
                    Roh r;
                    r.name = "LightSaber";
                    r.actor = griff;
                    r.knochen = "rWeapon[0]";
                    r.quelle = Blatt(a);
                    r.schwert = true;
                    gefunden.push_back(r);
                }
                ausTfu1(text, Blatt(a), gefunden);
                // Verweise auf Waffenlisten
                size_t q = 0;
                std::set<std::string> listen;
                while ((q = text.find(".xml<", q)) != std::string::npos) {
                    const size_t s = text.rfind('>', q);
                    if (s != std::string::npos) {
                        const std::string w = text.substr(s + 1, q + 4 - s - 1);
                        if (EndetMit(w, ".weapons.xml") || EndetMit(w, ".aiabilities.xml")) listen.insert(w);
                    }
                    q += 5;
                }
                for (const std::string& w : listen) {
                    const std::string pfad = suche.Finde(w);
                    const std::string lt = LiesText(p, pfad);
                    if (lt.empty()) { sage("weapon list not in the game: " + w); continue; }
                    ausTfu1(lt, Blatt(pfad), gefunden);
                    // Reihenfolge der Datei: Nah- und Fernkampf stehen gemischt
                    std::vector<std::pair<size_t, Roh>> neu;
                    for (const char* tag : { "MeleeWeapon", "RangedWeapon" }) {
                        for (const std::string& b : Bloecke(lt, tag)) {
                            Roh r;
                            r.name = Erster(b, "mWeaponNameCRC");
                            r.actor = Erster(b, "mWeaponActorFile");
                            r.knochen = Erster(b, "mWeaponEquipBoneCRC");
                            r.schwert = Erster(b, "mIsLightSaber") == "1";
                            r.quelle = Blatt(pfad);
                            if (!r.actor.empty()) neu.push_back({ lt.find(b), r });
                        }
                    }
                    std::stable_sort(neu.begin(), neu.end(), [](const auto& x, const auto& y) { return x.first < y.first; });
                    for (auto& x : neu) gefunden.push_back(x.second);
                }
            }
            a = suche.Finde(Erster(text, "mKeyBaseActor"));
        }
        if (gefunden.empty()) continue;
        if (dual == "1" && gefunden[0].name == "LightSaber" && gefunden[0].schwert && gefunden[0].knochen == "rWeapon[0]") {
            Roh r = gefunden[0];
            r.knochen = "lWeapon[0]";
            gefunden.insert(gefunden.begin() + 1, r);
        }
        roh = gefunden;
        traeger = a0;
        break;
    }

    std::set<std::string> belegt;
    for (const Roh& r : roh) {
        WaffeEintrag w;
        w.name = r.name;
        w.knochen = r.knochen.empty() ? "rWeapon[0]" : r.knochen;
        w.actor = suche.Finde(r.actor);
        if (w.actor.empty()) { sage(r.name + ": weapon actor not in the game: " + r.actor); continue; }
        if (!belegt.insert(Klein(w.knochen)).second) {
            sage("also in " + r.quelle + ", not loaded (hand already taken): " + Blatt(r.actor) + " on " + w.knochen);
            continue;
        }
        // Modell, Klinge und Farbe aus dem Waffen-Actor (oder seinem Basis-Actor)
        std::string a = w.actor, fx, spur;
        std::set<std::string> gesehen;
        while (!a.empty() && gesehen.size() < 8 && gesehen.insert(Klein(a)).second) {
            const std::string text = LiesText(p, a);
            if (w.gto.empty()) w.gto = Erster(text, "mkeyGTOModel");
            if (fx.empty()) fx = Erster(text, "mFXOn");
            if (spur.empty()) spur = Erster(text, "mTrailEffect");
            a = suche.Finde(Erster(text, "mKeyBaseActor"));
        }
        if (!w.gto.empty()) {
            const PakEintrag* e = p.Finde(w.gto);
            if (e == nullptr) { sage(Blatt(w.actor) + ": model not in the game: " + w.gto); w.gto.clear(); }
            else w.gto = e->name;
        }
        // mIsLightSaber taugt nicht als Zeichen: Elektrostab und Ewok-Speer tragen es auch.
        const std::string ka = Klein(Blatt(w.actor));
        w.schwert = ka.find("lightsaber") != std::string::npos || Klein(fx).find("saber") != std::string::npos;
        if (w.schwert) {
            if (FarbeAus(fx, w)) w.farbQuelle = fx;
            else if (FarbeAus(spur, w)) w.farbQuelle = spur;
            else {
                // Griffe der Spielerfiguren aus den Zusatzpaketen nennen keine Farbe - im Spiel
                // bestimmt sie der gewaehlte Kristall. Vorgabe: die Farbe aus den Filmen.
                static const char* const kFilm[][2] = { { "maul", "red" }, { "dooku", "red" }, { "sion", "red" }, { "vader", "red" },
                                                        { "windu", "purple" }, { "quigon", "green" }, { "fisto", "green" } };
                std::string farbe = "blue";
                for (const auto& x : kFilm) if (ka.find(x[0]) != std::string::npos) farbe = x[1];
                FarbeAus(farbe, w);
                w.farbQuelle = "not in the data (saber crystal), film colour";
            }
        }
        // Statt eines Knochens kann ein Marker der Figur genannt sein.
        if (w.knochen.find('[') == std::string::npos) {
            a = traeger;
            gesehen.clear();
            bool da = false;
            while (!da && !a.empty() && gesehen.size() < 8 && gesehen.insert(Klein(a)).second) {
                const std::string text = LiesText(p, a);
                for (const Marker& x : MarkerAus(text)) {
                    if (Klein(x.name) != Klein(w.knochen) || x.knochen.empty()) continue;
                    double z[3][3];
                    MarkerDrehung(x.dreh, z);
                    for (int i = 0; i < 3; ++i) for (int j = 0; j < 3; ++j) w.lage[i * 4 + j] = static_cast<float>(z[i][j]);
                    for (int j = 0; j < 3; ++j) w.lage[12 + j] = x.pos[j];
                    w.knochen = x.knochen;
                    da = true;
                    break;
                }
                a = suche.Finde(Erster(text, "mKeyBaseActor"));
            }
        }
        if (w.gto.empty() && !w.schwert) { sage(Blatt(w.actor) + ": no model"); belegt.erase(Klein(w.knochen)); continue; }
        aus.push_back(w);
    }
    return aus;
}

bool LadeWaffe(const Pakete& p, const WaffeEintrag& w, Modell& m, std::vector<Klinge>& klingen, std::string& fehler) {
    klingen.clear();
    m = Modell();
    if (!w.gto.empty()) {
        std::vector<uint8_t> roh;
        GtoDatei g;
        if (!p.Lies(w.gto, roh, fehler) || !g.Lies(roh, fehler) || !m.Lies(g, fehler)) return false;
    }
    if (!w.schwert) return true;
    const std::string text = LiesText(p, w.actor);
    const std::vector<Marker> marker = MarkerAus(text);
    const Marker *start = nullptr, *ende = nullptr, *spur = nullptr;
    for (const Marker& x : marker) {
        const std::string n = Klein(x.name);
        if (n == "saber_start") start = &x;
        else if (n == "saber_end") ende = &x;
        if (x.breite > 0.0f && (spur == nullptr || x.breite > spur->breite + 0.05f)) spur = &x;
    }
    if (start != nullptr && ende != nullptr) {
        Klinge k;
        std::copy(start->pos, start->pos + 3, k.von);
        std::copy(ende->pos, ende->pos + 3, k.bis);
        klingen.push_back(k);
        return true;
    }
    Marker vorgabe;
    vorgabe.breite = 1.0f;
    if (spur == nullptr) spur = &vorgabe;
    double achsen[3][3];
    MarkerDrehung(spur->dreh, achsen);
    const double* r = achsen[1];             // +Y des Markers
    // Ausdehnung des Griffs entlang der Klinge. Der Griff selbst zaehlt nur nahe der
    // Klingenachse (die Tonfas haben einen Quergriff).
    double tief = 1e9, hoch = -1e9;
    for (const Teilmesh& t : m.meshes) {
        for (size_t v = 0; v < t.Vertices(); ++v) {
            double d[3], s = 0.0, q = 0.0;
            for (int j = 0; j < 3; ++j) { d[j] = t.pos[v * 3 + static_cast<size_t>(j)] - spur->pos[j]; s += d[j] * r[j]; }
            for (int j = 0; j < 3; ++j) { const double e = d[j] - s * r[j]; q += e * e; }
            if (q > 0.045 * 0.045) continue;
            tief = std::min(tief, s);
            hoch = std::max(hoch, s);
        }
    }
    auto punkt = [&](double s, float aus[3]) { for (int j = 0; j < 3; ++j) aus[j] = static_cast<float>(spur->pos[j] + s * r[j]); };
    const double lang = spur->breite;
    const double anfang = (hoch > -1e8 && hoch > 0.0 && hoch < lang * 0.9) ? hoch : 0.0;
    Klinge k;
    punkt(anfang, k.von);
    punkt(lang, k.bis);
    klingen.push_back(k);
    if (tief < 1e8 && tief > 0.15) {         // die Spur beginnt weit vor dem Griff: Doppelklinge
        Klinge z;
        punkt(tief, z.von);
        punkt(0.0, z.bis);
        klingen.push_back(z);
    }
    return true;
}

} // namespace tfu
