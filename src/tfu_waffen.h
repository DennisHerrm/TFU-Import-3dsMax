// ============================================================
//  TFU Import - Waffen einer Figur
//
//  Die Spiele legen Waffen als eigene Modelle ab (.../Handheld/...) und
//  haengen sie zur Laufzeit an einen Handknochen. Welche Waffe zu welcher
//  Figur gehoert, steht in den Textdateien:
//
//    TFU1  <ActorWeaponDef> (mWeaponActorFile, mWeaponEquipBone) in der
//          *.actor.xml oder in der dort genannten *.aiabilities.xml
//    TFU2  <weapons_asset> der *.actor.xml -> *.weapons.xml
//          (MeleeWeapon / RangedWeapon: mWeaponActorFile, mWeaponEquipBoneCRC)
//    beide Spielerfiguren: Jedi_LightSaber_Hilt_Actor (rechte Hand), in TFU2
//          mit Jedi_LightSaber_Dual_Saber = 1 ein zweites in der linken
//    Fehlt etwas, gilt der Basis-Actor (mKeyBaseActor).
//  Viele Modelle dienen auch als Kostuem des Spielers (playerStormtrooper ...).
//  Dann zaehlt der Actor der Figur selbst: ein Stormtrooper traegt das E-11 und
//  nicht Starkillers Lichtschwerter.
//
//  Die Waffe sitzt ohne Versatz am Knochen (rWeapon[0] / lWeapon[0]). Nennt die
//  Liste statt eines Knochens einen Marker der Figur (Dark Trooper:
//  "BladeAttachPoint"), gelten dessen Knochen, Lage und Drehung.
//  Die Klinge steht im Waffen-Actor:
//    Marker saber_start -> saber_end                        (die meisten)
//    sonst der MotionTrailMarker: Lage, Richtung +Y seiner Drehung und
//    mTrailWidth als Laenge; der Griff wird uebersprungen. Reicht die Spur
//    nach hinten ueber den Griff hinaus, ist es eine Doppelklinge (Maul).
//  Gegenprobe: die Figuren tragen eigene Marker saber_1_ .. saber_3_ an
//  rWeapon[0] bei (0, 0.3, 0) .. (0, 0.75, 0) - dieselbe Achse.
// ============================================================
#pragma once

#include "tfu_katalog.h"
#include "tfu_model.h"

#include <string>
#include <vector>

namespace tfu {

struct Klinge {
    float von[3] = { 0, 0, 0 };      // im Raum der Waffe, Meter
    float bis[3] = { 0, 0, 0 };
};

struct WaffeEintrag {
    std::string name;                // Name im Spiel, z.B. "LightSaber"
    std::string actor;               // *.actor.xml der Waffe
    std::string gto;                 // Modell (kann leer sein: nur eine Klinge)
    std::string knochen;             // Knochen der Figur, z.B. "rWeapon[0]"
    float lage[16] = { 1,0,0,0, 0,1,0,0, 0,0,1,0, 0,0,0,1 };   // am Knochen (Zeilenvektoren, Meter)
    bool schwert = false;            // hat eine leuchtende Klinge
    float farbe[3] = { 1, 1, 1 };    // Leuchtfarbe der Klinge
    std::string farbName;            // "red", "blue" ...
    std::string farbQuelle;          // woher die Farbe kommt (fuer das Protokoll)
};

// Die Waffen einer Figur: je Knochen eine (die Standardwaffe).
// protokoll: auch die uebergangenen Waffen und was fehlt.
std::vector<WaffeEintrag> WaffenDer(const Pakete& p, const FigurEintrag& f, std::vector<std::string>* protokoll = nullptr);

// Modell und Klingen einer Waffe laden. Das Modell kann leer sein (nur Klinge).
bool LadeWaffe(const Pakete& p, const WaffeEintrag& w, Modell& m, std::vector<Klinge>& klingen, std::string& fehler);

// Eine FigurEintrag-Huelle fuer LoeseMaterialien (gleiche Regeln wie bei Figuren).
FigurEintrag AlsFigur(const Pakete& p, const WaffeEintrag& w);

} // namespace tfu
