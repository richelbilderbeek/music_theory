//---------------------------------------------------------------------------
/*
MusicTheory, WebAssembly interface
Copyright (C) 2012-2026 Richel Bilderbeek

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.
*/
//---------------------------------------------------------------------------
// Thin C interface around ribi::Music, compiled to WebAssembly
// with Emscripten so the tool can run in a web browser.
//
// The logic mirrors QtMusicTheorySingleScaleDialog,
// QtMusicTheoryMultiScaleDialog and the chord relation widgets:
// the chords that fit the selected scale(s) are the vertices,
// the number of notes two chords share are the edges.
// The results are returned as JSON, which the web page draws.
//---------------------------------------------------------------------------
#include "musicchord.h"
#include "musicnote.h"
#include "musicscale.h"

#include <algorithm>
#include <sstream>
#include <string>
#include <vector>

#ifdef __EMSCRIPTEN__
#include <emscripten/emscripten.h>
#else
#define EMSCRIPTEN_KEEPALIVE
#endif

namespace {

std::string g_result;

using ChordPtr = boost::shared_ptr<ribi::Music::Chord>;

/// The chord types, in the same order as Chord::CreateChords
const std::vector<std::string>& GetChordTypeNames()
{
  static const std::vector<std::string> v = [](){
    std::vector<std::string> w;
    for (const auto& c: ribi::Music::Chord::CreateChords(ribi::Music::Note(0)))
    {
      w.push_back(c->GetName());
    }
    return w;
  }();
  return v;
}

std::string ToJson(const std::string& s)
{
  std::string r = "\"";
  for (const char c: s)
  {
    if (c == '"' || c == '\\') r += '\\';
    r += c;
  }
  return r + "\"";
}

std::string ToJson(const std::vector<std::string>& v)
{
  std::string r = "[";
  for (std::size_t i = 0; i != v.size(); ++i)
  {
    if (i) r += ",";
    r += ToJson(v[i]);
  }
  return r + "]";
}

std::vector<std::string> ToStrs(const std::vector<ribi::Music::Note>& notes)
{
  std::vector<std::string> v;
  for (const auto& n: notes) v.push_back(n.ToStr());
  return v;
}

/// Is the chord type selected in the bit mask?
bool UserWantsIt(const ChordPtr& chord, const int chord_type_mask)
{
  const auto& names = GetChordTypeNames();
  const auto i = std::find(names.begin(), names.end(), chord->GetName());
  if (i == names.end()) return false;
  return chord_type_mask & (1 << (i - names.begin()));
}

/// Obtain the chords that fit the scale and are selected by the user
std::vector<ChordPtr> GetChords(
  const boost::shared_ptr<ribi::Music::Scale>& scale,
  const int chord_type_mask)
{
  std::vector<ChordPtr> v;
  for (const auto& chord: ribi::Music::Chord::CreateAllChords())
  {
    if (scale->Fits(chord) && UserWantsIt(chord, chord_type_mask))
    {
      v.push_back(chord);
    }
  }
  return v;
}

boost::shared_ptr<ribi::Music::Scale> CreateScale(
  const int root, const int scale_index)
{
  const auto v = ribi::Music::Scale::CreateScales(ribi::Music::Note(root));
  return v.at(scale_index);
}

} //~namespace

extern "C" {

/// JSON array of all scale names, e.g. ["blues","harmonic minor",...]
EMSCRIPTEN_KEEPALIVE
const char * music_scale_names()
{
  std::vector<std::string> v;
  for (const auto& s: ribi::Music::Scale::CreateScales(ribi::Music::Note(0)))
  {
    v.push_back(s->GetName());
  }
  g_result = ToJson(v);
  return g_result.c_str();
}

/// JSON array of all chord type names, e.g. ["aug","dim","major",...]
/// The index is the bit in the chord_type_mask of music_relations
EMSCRIPTEN_KEEPALIVE
const char * music_chord_type_names()
{
  g_result = ToJson(GetChordTypeNames());
  return g_result.c_str();
}

/// JSON array of all note names, e.g. ["C","C#","D",...]
EMSCRIPTEN_KEEPALIVE
const char * music_note_names()
{
  g_result = ToJson(ToStrs(ribi::Music::Note::GetAllNotes()));
  return g_result.c_str();
}

/// The chord relations of one scale (set root_2 to -1)
/// or of two scales, as JSON:
///
///   {
///     "notes_1": ["C","D",...],
///     "notes_2": [...],
///     "chords": [{"name":"C","notes":["C","E","G"],"in":1}, ...],
///     "edges": [[i,j,n_same_notes], ...]
///   }
///
/// "in" is 1 if the chord fits scale 1 only, 2 for scale 2 only, 3 for both.
EMSCRIPTEN_KEEPALIVE
const char * music_relations(
  const int root_1, const int scale_1,
  const int root_2, const int scale_2,
  const int chord_type_mask)
{
  try
  {
    const auto s1 = CreateScale(root_1, scale_1);
    const auto chords_1 = GetChords(s1, chord_type_mask);
    std::vector<ChordPtr> chords_2;
    std::vector<ribi::Music::Note> notes_2;
    if (root_2 >= 0)
    {
      const auto s2 = CreateScale(root_2, scale_2);
      chords_2 = GetChords(s2, chord_type_mask);
      notes_2 = s2->GetNotes();
    }

    // Collect all chords, as ribi::CollectChords does
    const auto contains = [](const std::vector<ChordPtr>& v, const ChordPtr& c)
    {
      return std::any_of(v.begin(), v.end(),
        [c](const ChordPtr& d) { return c->ToStr() == d->ToStr(); });
    };
    std::vector<ChordPtr> chords = chords_1;
    for (const auto& c: chords_2)
    {
      if (!contains(chords, c)) chords.push_back(c);
    }

    std::ostringstream s;
    s << "{\"notes_1\":" << ToJson(ToStrs(s1->GetNotes()))
      << ",\"notes_2\":" << ToJson(ToStrs(notes_2))
      << ",\"chords\":[";
    for (std::size_t i = 0; i != chords.size(); ++i)
    {
      const int in = (contains(chords_1, chords[i]) ? 1 : 0)
                   + (contains(chords_2, chords[i]) ? 2 : 0);
      if (i) s << ",";
      s << "{\"name\":" << ToJson(chords[i]->ToStr())
        << ",\"notes\":" << ToJson(ToStrs(chords[i]->GetNotes()))
        << ",\"in\":" << in << "}";
    }
    s << "],\"edges\":[";
    bool first = true;
    for (std::size_t i = 0; i != chords.size(); ++i)
    {
      for (std::size_t j = i + 1; j != chords.size(); ++j)
      {
        const int same = ribi::Music::Chord::CountSameNotes(chords[i], chords[j]);
        if (!same) continue;
        if (!first) s << ",";
        first = false;
        s << "[" << i << "," << j << "," << same << "]";
      }
    }
    s << "]}";
    g_result = s.str();
  }
  catch (const std::exception& e)
  {
    g_result = "{\"error\":" + ToJson(e.what()) + "}";
  }
  return g_result.c_str();
}

} //~extern "C"
