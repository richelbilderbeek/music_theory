// Tests all classes and dialogs, used to measure the code coverage
#include <cstdlib>
#include <iostream>
#include <stdexcept>
#include <string>
#include <vector>

#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QGraphicsView>
#include <QPushButton>
#include <QTimer>

#include "musicchord.h"
#include "musicnote.h"
#include "musicscale.h"
#include "musictheorymenudialog.h"
#include "qtchordedge.h"
#include "qtchordrelationswidget.h"
#include "qtchordvertex.h"
#include "qtmultiscalechordrelationswidget.h"
#include "qtmusictheorymenudialog.h"
#include "qtmusictheorymultiscaledialog.h"
#include "qtmusictheorysinglescaledialog.h"

namespace {

int n_errors = 0;

void check(const bool condition, const std::string& description)
{
  if (!condition)
  {
    std::cerr << "Test failed: " << description << '\n';
    ++n_errors;
  }
}

using ribi::Music::Chord;
using ribi::Music::Note;
using ribi::Music::Scale;

void test_note()
{
  for (int i=0; i!=24; ++i)
  {
    check(Note(i).ToInt() == i % 12, "Note from int");
  }
  try { Note(-1); check(false, "A negative note must throw"); }
  catch (const std::logic_error&) {}

  for (const std::string s: { "C", "C#", "Db", "D", "E", "Eb", "F", "F#", "G", "Gb", "A", "A#", "B", "Bb" })
  {
    check(Note(s).ToStr() == s, "Note from string " + s);
  }
  check(Note("Cb").ToInt() == 11, "C flat is B");
  for (const std::string s: { "", "H", "c", "C#b", "Cx" })
  {
    try { Note n(s); check(false, "An invalid note must throw: " + s); }
    catch (const std::logic_error&) {}
  }
  check(Note(Note::Letter::E, Note::Accidental::flat).ToStr() == "Eb", "Note from letter");
  check(Note("C#") == Note("Db"), "Enharmonic notes are equal");
  check(Note("C") < Note("D"), "Notes can be sorted");
  check(Note::GetAllNotes().size() == 12, "There are 12 notes");
  check(!Note::GetVersion().empty(), "Note version");
  check(!Note::GetVersionHistory().empty(), "Note version history");
}

void test_chords()
{
  const auto chords = Chord::CreateAllChords();
  check(chords.size() == 12 * 8, "Number of chords");
  for (const auto& chord: chords)
  {
    check(!chord->GetName().empty(), "Chord name");
    check(chord->GetNotes().size() >= 3, "A chord has at least three notes");
    check(Chord::CreateChord(chord->ToStr())->ToStr() == chord->ToStr(), "Create a chord from its name");
  }
  check(Chord::CountSameNotes(Chord::CreateChord("C"), Chord::CreateChord("Am")) == 2, "C and Am share two notes");
  check(!Chord::GetVersion().empty(), "Chord version");
  check(!Chord::GetVersionHistory().empty(), "Chord version history");
  Chord::Test();
}

void test_scales()
{
  const auto scales = Scale::CreateScales(Note("C"));
  check(scales.size() == 9, "Number of scales");
  for (const auto& scale: scales)
  {
    check(Scale::CreateScale(scale->GetName(), Note("C"))->GetName() == scale->GetName(), "Create a scale from its name");
    check(scale->GetNotes().front() == Note("C"), "A scale starts at its root");
  }
  const auto major = Scale::CreateScale("major", Note("C"));
  check(major->Fits(Chord::CreateChord("C")), "C fits in C major");
  check(!major->Fits(Chord::CreateChord("C#")), "C# does not fit in C major");
  try { Scale::CreateScale("nonsense", Note("C")); check(false, "An unknown scale must throw"); }
  catch (const std::logic_error&) {}
  check(!Scale::GetVersion().empty(), "Scale version");
  check(!Scale::GetVersionHistory().empty(), "Scale version history");
  Scale::Test();
}

void test_menu_dialog()
{
  ribi::MusicTheoryMenuDialog d;
  check(d.Execute( { "MusicTheory" } ) == 0, "Run without arguments");
  check(d.Execute( { "MusicTheory", "nonsense" } ) == 1, "Run with an unknown argument");
  check(d.GetVersionHistory().size() == 4, "Version history");
}

void close_modal_dialogs_regularly()
{
  QTimer * const timer = new QTimer;
  QObject::connect(timer, &QTimer::timeout,
    []()
    {
      if (QWidget * const w = QApplication::activeModalWidget()) { w->close(); }
    }
  );
  timer->start(100);
}

void test_qt_items()
{
  check(!QtChordEdge::GetVersion().empty(), "QtChordEdge version");
  check(!QtChordEdge::GetVersionHistory().empty(), "QtChordEdge version history");
  check(!ribi::QtChordVertex::GetVersionHistory().empty(), "QtChordVertex version history");
  check(!ribi::QtChordRelationsWidget::GetVersionHistory().empty(), "QtChordRelationsWidget version history");
  check(!ribi::QtMultiScaleChordRelationsWidget::GetVersionHistory().empty(), "QtMultiScaleChordRelationsWidget version history");

  // Draw a chord on the screen
  QGraphicsScene scene;
  QGraphicsView view(&scene);
  boost::shared_ptr<Chord> chord = Chord::CreateChord("Am");
  ribi::QtChordVertex * const vertex = new ribi::QtChordVertex(chord);
  vertex->SetColor(Qt::red);
  scene.addItem(vertex);
  check(vertex->toolTip() == "A-C-E", "A chord vertex shows the notes as a tooltip");
  view.show();
  view.grab();
}

void test_qt_single_scale_dialog()
{
  ribi::QtMusicTheorySingleScaleDialog d;
  d.show();
  d.resize(400, 400);
  QComboBox * const root = d.findChild<QComboBox*>("root");
  QComboBox * const scale = d.findChild<QComboBox*>("scale");
  for (int i=0; i!=root->count(); ++i) { root->setCurrentIndex(i); }
  for (int i=0; i!=scale->count(); ++i) { scale->setCurrentIndex(i); }
  for (QCheckBox * const box: d.findChildren<QCheckBox*>())
  {
    box->setChecked(!box->isChecked());
    box->setChecked(!box->isChecked());
  }
  d.grab();
}

void test_qt_multi_scale_dialog()
{
  ribi::QtMusicTheoryMultiScaleDialog d;
  d.show();
  d.resize(400, 400);
  for (const std::string name: { "root_1", "root_2", "scale_1", "scale_2" })
  {
    QComboBox * const box = d.findChild<QComboBox*>(name.c_str());
    for (int i=0; i!=box->count(); ++i) { box->setCurrentIndex(i); }
  }
  // Two different scales, so that chords are in one, the other or both scales
  d.findChild<QComboBox*>("root_1")->setCurrentText("C");
  d.findChild<QComboBox*>("root_2")->setCurrentText("G");
  d.findChild<QComboBox*>("scale_1")->setCurrentText("major");
  d.findChild<QComboBox*>("scale_2")->setCurrentText("major");
  for (QCheckBox * const box: d.findChildren<QCheckBox*>())
  {
    box->setChecked(true);
  }
  d.grab();
  for (QCheckBox * const box: d.findChildren<QCheckBox*>())
  {
    box->setChecked(false);
  }
  d.grab();
}

void test_qt_menu_dialog()
{
  ribi::QtMusicTheoryMenuDialog d;
  d.show();
  d.findChild<QPushButton*>("button_about")->click();
  d.findChild<QPushButton*>("button_start_singlescale")->click();
  d.findChild<QPushButton*>("button_start_multiscale")->click();
  d.findChild<QPushButton*>("button_quit")->click();
  check(!d.isVisible(), "Quit closes the menu");
}

} //~namespace

int main(int argc, char * argv[])
{
  test_note();
  test_chords();
  test_scales();
  test_menu_dialog();

  QApplication app(argc, argv);
  close_modal_dialogs_regularly();
  test_qt_items();
  test_qt_single_scale_dialog();
  test_qt_multi_scale_dialog();
  test_qt_menu_dialog();

  if (n_errors != 0)
  {
    std::cerr << n_errors << " test(s) failed\n";
    return EXIT_FAILURE;
  }
  std::cout << "All tests passed\n";
  return EXIT_SUCCESS;
}
