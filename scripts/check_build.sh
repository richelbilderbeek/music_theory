#!/bin/bash
#
# Builds all Qt Creator projects (.pro files) in this folder,
# runs the console versions and collects the code coverage.
#
# Usage, from the root of this repository:
#
#   ./scripts/check_build.sh
#
# Used by .github/workflows/check_build.yaml
#
set -e

# Download the other GitHub repositories this project depends on,
# using the scripts of this repository
for script in download_other_githubs download_other_githubs.sh install_other_githubs install_other_githubs.sh
do
  if [ -f "${script}" ]; then
    echo "Running ${script}"
    bash "${script}" || true
  fi
done

# Download the other GitHub repositories the project files refer to,
# that have not been downloaded yet
for folder in $(grep -hoE '\.\./[A-Za-z0-9_]+' -- *.pro *.pri 2>/dev/null | sort -u | sed 's#\.\./##')
do
  if [ ! -d "../${folder}" ]; then
    echo "Downloading ${folder}"
    git clone --depth 1 "https://github.com/richelbilderbeek/${folder}" "../${folder}" || true
  fi
done

# Unzip the libraries that are stored as zip files in RibiLibraries
if [ -d ../RibiLibraries ]; then
  (cd ../RibiLibraries && sh fparser.sh > /dev/null 2>&1) || true
  (cd ../RibiLibraries && sh bigint.sh > /dev/null 2>&1) || true
  # The bundled Qwt misses an include needed by recent Qt5 versions
  for qwt_file in $(grep -lE "QPainterPath" ../RibiLibraries/qwt-6*/src/*.cpp 2>/dev/null)
  do
    grep -q "#include <QPainterPath>" "${qwt_file}" || sed -i '1i #include <QPainterPath>' "${qwt_file}"
  done
  # Recent compilers do not allow a template-id for a destructor, e.g. '~QwtSeriesStore<T>()'
  sed -i -E 's/~([A-Za-z]+)<T>\(\)/~\1()/' ../RibiLibraries/qwt-6*/src/*.h 2>/dev/null || true
fi

# Extra settings, appended after the .pro file is read:
# - link to Boost.Timer, which is no longer header-only in recent Boost versions
# - allow the use of the deprecated Boost.Timer header
# - allow warnings, as these were not warnings yet when this code was written
# - use the current compiler, instead of an old one like g++-5
# - measure the code coverage
qmake_extra_args=(
  -after
  "CONFIG += debug"
  "QT += concurrent printsupport svg opengl"
  "QMAKE_CXX = g++"
  "QMAKE_LINK = g++"
  "DEFINES += BOOST_TIMER_ENABLE_DEPRECATED"
  "LIBS += -lboost_timer -lboost_chrono"
  "QMAKE_CXXFLAGS += -Wno-error --coverage"
  "QMAKE_CFLAGS += --coverage"
  "QMAKE_LFLAGS += --coverage"
)

mkdir -p coverage

# A helper that writes the code coverage data when a program is stopped or crashes,
# so that also programs that do not end by themselves (e.g. GUIs) give code coverage
gcov_helper="$(pwd)/coverage/gcov_on_signal.cpp"
cat > "${gcov_helper}" << 'HELPER'
#include <csignal>
#include <cstdlib>
#include <initializer_list>
#include <unistd.h>
#ifdef QT_CORE_LIB
#include <QCoreApplication>
#include <QMetaObject>
#endif
extern "C" void __gcov_dump(void);
namespace {
  void dump_and_exit(int) { __gcov_dump(); std::_Exit(0); }
  // A crash still gives code coverage, after which the program crashes as usual
  void dump_and_crash(int s) { __gcov_dump(); std::signal(s, SIG_DFL); std::raise(s); }
  // A Qt program is asked to quit, so that also the code after its event loop is run.
  // If it has not quit after a few seconds, the code coverage is written anyway
  void quit_or_dump_and_exit(int s) {
    #ifdef QT_CORE_LIB
    if (QCoreApplication::instance()) {
      std::signal(SIGALRM, dump_and_exit);
      alarm(5);
      QMetaObject::invokeMethod(QCoreApplication::instance(), "quit", Qt::QueuedConnection);
      return;
    }
    #endif
    dump_and_exit(s);
  }
  struct GcovOnSignal {
    GcovOnSignal() {
      std::signal(SIGTERM, quit_or_dump_and_exit);
      std::signal(SIGINT, dump_and_exit);
      for (const int s: {SIGABRT, SIGFPE, SIGSEGV}) std::signal(s, dump_and_crash);
    }
  } gcov_on_signal;
}
HELPER

# The .pro files are in the root folder, or else in subfolders
pro_files=$(ls -- *.pro 2>/dev/null || find . -mindepth 2 -maxdepth 2 -name "*.pro" | sort)

root_folder=$(pwd)
n_built=0
for pro_path in ${pro_files}
do
  cd "${root_folder}/$(dirname "${pro_path}")"
  pro_file=$(basename "${pro_path}")
  # Wt (for websites), libnds (for the Nintendo DS) and Urho3D (for 3D) are not available
  if grep -qE 'Wt\.pri|CppWt|GeneralWeb\.pri|WebApplication\.pri|libnds|Urho3D|(^|[ /])wt[a-z_]*\.(cpp|h)' "${pro_file}" ||
    [[ "${pro_file}" == *Website* ]]; then
    echo "Skipping ${pro_file}, as it needs Wt, libnds or Urho3D"
    continue
  fi

  echo "Building ${pro_file}"
  rm -f Makefile Makefile.Debug Makefile.Release .qmake.stash
  # Each project gets its own build folder, so object files are never shared
  # between projects that use different compiler settings
  build_folder="build_$(basename "${pro_file}" .pro)"
  qmake "${pro_file}" "${qmake_extra_args[@]}" \
    "OBJECTS_DIR = ${build_folder}" "MOC_DIR = ${build_folder}" \
    "RCC_DIR = ${build_folder}" "UI_DIR = ${build_folder}" \
    "SOURCES += ${gcov_helper}"
  make -j"$(nproc)"
  n_built=$((n_built + 1))

  # Run the program, to collect code coverage.
  # A test program (with a name ending on 'Test') must end by itself and succeed.
  # Other programs that do not end by themselves (e.g. GUIs) are stopped after 20 seconds,
  # and these may fail
  executable=$(basename "${pro_file}" .pro)
  if [ -x "${executable}" ]; then
    echo "Running ${executable}"
    if [[ "${executable}" == *Test ]]; then
      timeout 300 "./${executable}"
    else
      timeout -k 10 20 "./${executable}" < /dev/null > /dev/null 2>&1 || true
    fi
  fi
done

cd "${root_folder}"

if [ "${n_built}" -eq 0 ]; then
  echo "::warning::No project could be built, as all need Wt, libnds or Urho3D"
fi

echo "Collecting code coverage"
# Only measure the code coverage of this repository's own code,
# not of system headers (e.g. Boost, Qt), other repositories or generated code.
# Lines with only a brace are not measured, as these can be the code that only runs when an exception is thrown
# The code coverage of all programs is combined
# Only the build folders of this script are searched, as a repository may contain old coverage files
gcovr --root . build_*/ \
  --exclude '(.*/)?build_[^/]*/.*' --exclude 'coverage/.*' \
  --exclude '(.*/)?(moc|qrc|ui)_[^/]*' --exclude '(.*/)?[^/]*_test\.cpp' \
  --gcov-ignore-parse-errors=all \
  --exclude-noncode-lines \
  --xml coverage/coverage.xml \
  --txt coverage/coverage.txt \
  --fail-under-line 100 \
  --print-summary || { cat coverage/coverage.txt; echo "::error::Code coverage must be 100%"; exit 1; }

echo "Success: all projects built, code coverage is 100%"
