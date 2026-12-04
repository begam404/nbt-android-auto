// cluster_hud - text encoding, FBlock instance and vehicle profile for nbt_cluster (REQ-091 A4).
// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
//
// Until REQ-091 nbt_cluster could only talk to the 6WB cluster: FBlock 0x82 instance 00 in the MOST header, payload
// instances 0x1A..0x1C for the text fields, and every text was sent as ISO-8859-15 with characters outside Latin-1
// replaced by '?'. That is why Korean road names arrived in the cluster as "?????".
//
// Everything a car decides and this repository does not (FBlock instance 0x82/00 vs 0x82/02 = HUD, MOST string
// encoding 0x00 UTF-16 / 0x01 ISO-8859-15 / 0x02 UTF-8, which payload instance is which field, whether the cluster has
// RoadIcon areas and a lane strip) is a runtime setting here, so a car test is a settings file or one command line -
// no rebuild. The default profile is the behaviour that was verified on the 6WB car, byte for byte.
//
// Pure C++98 without the DSI/MOST headers, so tests/host can compile it with a host compiler (g++/clang++).
#ifndef NBT_CLUSTER_HUD_HPP
#define NBT_CLUSTER_HUD_HPP

#include <stdint.h>
#include <stddef.h>
#include <string>
#include <vector>

namespace cluster_hud {

// First byte of a MOST string = its encoding (docs/CLUSTER-HUDTERMINAL.md, MOST specification).
enum TextEncoding {
    kUtf16 = 0x00,      // UTF-16, big endian; terminator 0x00 0x00
    kIso885915 = 0x01,  // ISO-8859-15, one byte per character; terminator 0x00 (car-verified on the 6WB)
    kUtf8 = 0x02        // UTF-8; terminator 0x00
};

// Length of the string terminator in bytes for this encoding (1 for the single-byte encodings, 2 for UTF-16).
size_t terminatorLength(TextEncoding enc);

// Characters (not bytes) of a UTF-8 string; a broken byte sequence counts as one character each.
size_t charCount(const std::string& s);

// The first maxChars characters of a UTF-8 string (cut on a character boundary, never inside one).
std::string cutChars(const std::string& s, size_t maxChars);

// UTF-8 -> ISO-8859-15: Latin-1 range directly, the euro sign, everything else '?'. The proven 0x01 path.
std::string toIso(const std::string& s);

// UTF-8 -> UTF-16 big endian without terminator. Characters outside the BMP (and broken sequences) become '?'.
std::string toUtf16Be(const std::string& s);

// UTF-8 -> the string bytes for this encoding, without terminator.
std::string encode(TextEncoding enc, const std::string& utf8);

// A vehicle profile: which FBlock instance carries the commands and which payload instance is which field.
// Field numbers used by nbt_cluster:
//   0 street (top line, right aligned), 1 distance (big), 2 unit (small); 0 = the profile has no such field.
struct Profile {
    const char* name;
    unsigned char blockInst;   // MOST header FBlock instance: 0x00 cluster, 0x02 windshield HUD
    TextEncoding enc;
    unsigned streetInst, distInst, unitInst; // payload instances (u16) of the text fields
    bool distUnitCombined;     // distance and unit in one field (windshield HUD: ~5 characters)
    bool icons;                // RoadIcon bitmap areas 0x18/0x19 exist (road shield, speed sign)
    bool lanes;                // lane strip 0x23/0x24 exists
    unsigned areaInst;         // container shown/hidden around the guidance (0x17); 0 = not used
    bool bar;                  // distance bar 0x35 exists
    unsigned streetChars;      // characters the street field shows (15 on the 6WB; the field cuts, not wraps)
};

// The car-verified 6WB profile: 0x82/00, ISO-8859-15, text in 0x1A/0x1B/0x1C, icons and lanes.
Profile defaultProfile();
// BMW F10 (2013) 6WA with the windshield HUD: commands to 0x82/02, text as UTF-16 (Korean), distance and unit in one
// field. Car-unverified (REQ-091): the instances and the encoding are the values to confirm on the car with --texttest.
Profile sixWaHudProfile();

// 0x210 TextareaSetText: [inst u16][encoding u8][text][terminator]
std::vector<unsigned char> textParams(unsigned inst, TextEncoding enc, const std::string& utf8);
// 0x210 for one profile field; empty when the profile has no instance for that field.
std::vector<unsigned char> fieldTextParams(const Profile& p, int field, const std::string& utf8);

// ---- settings (cluster.conf) ---------------------------------------------------------------------------------------
// One "key=value" per line, '#' starts a comment, blank lines are ignored. Keys:
//   profile = 6wb | 6wa-hud          (sets every other value first, the keys below override single values)
//   fblock  = 0x00 | 0x02            FBlock instance in the MOST header
//   encoding = utf16 | iso | utf8    MOST string encoding of the text fields
//   street / dist / unit = 0x1a ...  payload instance of that text field, 0 = field not used
//   dist_unit = 1 | 0                distance and unit in one field
//   icons = 1 | 0, lanes = 1 | 0, bar = 1 | 0, area = 0x17 (0 = none), street_chars = 15
// Unknown keys are ignored (a newer settings file on an older program must not stop the guidance); a value that cannot
// be parsed is reported in *error and the key keeps its previous value.
int parseSettings(const std::string& text, Profile& p, std::string* error);

bool parseEncoding(const std::string& name, TextEncoding* out);
const char* encodingName(TextEncoding enc);
bool parseProfileName(const std::string& name, Profile* out);
bool parseBlockInst(const std::string& value, unsigned char* out);

// Profiles in one place, so the settings parser and the command line agree.
bool applyProfileName(const std::string& name, Profile& p, std::string* error);

} // namespace cluster_hud

#endif
