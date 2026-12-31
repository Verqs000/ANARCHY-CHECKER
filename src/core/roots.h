// Who really vouches for a signature. Anyone can make a certificate that says "Valve"; Windows believes it as soon as the maker's
// own root certificate is added to the PC. So the root has to be one that is public, not only one this PC was told to believe.
#pragma once
#include "util.h"
namespace anarchy {
enum class RootKind { Public, Added, Unlisted };      // Added: somebody put it on this PC. Unlisted: in Windows' own store, but not on Microsoft's list
RootKind rootKind(const std::string& sha1);           // upper-case SHA-1 of the root certificate
struct AddedRoot { std::string sha1, name, store; bool canSignPrograms = false; i64 from = 0; };
std::vector<AddedRoot> addedRoots();                  // every root on this PC that is not public
std::string rootListNote();                           // "" when it could, or why not
bool rootListVerified();                              // Microsoft's own signed list of public roots could be read and checked
bool builtInRoot(const std::string& sha1);
}
