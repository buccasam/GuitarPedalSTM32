#pragma once

// Checks the chain's modules' sound (all, or the named ones), printing a line each: how many look wrong (check.cpp)
int Check_Modules(int nNames, char **names);

// Plays a file (raw 32-bit floats at 48 kHz) through one module at its defaults: 0 if it could
int Play_Module(const char *name, const char *inPath, const char *outPath, int nSet, char **set);
