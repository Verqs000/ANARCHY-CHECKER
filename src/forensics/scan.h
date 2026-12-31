// The deep scan: every place Windows remembers what ran, what was deleted, and whether somebody cleaned up.
// Read-only. Nothing leaves the PC unless the player saves and sends the report.
#pragma once
#include "../core/trust.h"
#include <atomic>
namespace anarchy::fx {
enum class Grade { Note, Look, Strong, Proof };           // Proof = cannot have an innocent explanation; everything else is for a person to judge
const char* gradeName(Grade g);
struct Item { std::string section, source, name, path, verdict, why; i64 when = 0; Grade grade = Grade::Note; };
struct Section { std::string name, status; size_t items = 0; bool complete = true; double seconds = 0; };
struct Result { std::vector<Item> items; std::vector<Section> sections; int coverage = 0; i64 started = 0; double seconds = 0; Grade worst() const { Grade g = Grade::Note; for (auto& i : items) g = std::max(g, i.grade); return g; } size_t count(Grade g) const { size_t n = 0; for (auto& i : items) n += i.grade == g; return n; } };
struct Progress { std::atomic<int> done{ 0 }, total{ 0 }; std::atomic<bool> cancel{ false }; };
void tidy(Result& r);                                                        // joins lines about the same program
Result scan(TrustService& trust, int days, Progress& p);
void correlate(Result& r);                                 // joins the same story told by independent records
std::string report(const Result& r);
}
