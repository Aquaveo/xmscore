Common Idioms {#XmscoreCommonIdioms}
==============

\tableofcontents

This page collects the patterns that downstream XMS libraries (xmsgrid,
xmsinterp, xmsmesher, xmsextractor) rely on most heavily. The doxygen
reference for every individual macro and class is reachable from the
[Module Overview](@ref XmscoreModules); this page exists so that a new
contributor can see the shape of the *idiom* rather than just the
signature.

Logging with `XM_LOG` {#IdiomXmLog}
---------------------

Use \ref XM_LOG to record an error, warning, debug, or info message.

```cpp
#include <xmscore/misc/XmLog.h>

if (file.empty())
{
  XM_LOG(xmlog::error, "Input file path is empty.");
  return false;
}
```

The first argument is one of `xmlog::info`, `xmlog::warning`, `xmlog::error`, or
`xmlog::debug` — see `xms::xmlog::MessageTypeEnum`. The macro records the call
site (`__FILE__` / `__LINE__`) automatically. `xmlog::error` messages are also
pushed onto the stackable error stack, which lets callers (typically tests, or
Python wrappers) report the *list* of errors that produced a failure rather
than just the last one.

To consume the stack:

```cpp
xms::XmLog& log = xms::XmLog::Instance();
if (log.ErrCount() > 0)
{
  std::string errors = log.GetAndClearStackStr();   // newline-separated
  // or:
  xms::MessageStack stack = log.GetAndClearStack(); // (level, message) pairs
}
```

`GetAndClearStack*` clears the stack as a side effect; call it from the layer
that owns reporting and not from inside library code.

The log file is created when the first message is logged, so a process that
only queries the stack leaves no file behind. Its name comes from the first of:

1. `xms::XmLog::LogFilenameCallback()`, when an application sets it. Set it
   before anything is logged.
2. A unique `<random>debug.log` in the folder the `XMS_PYTHON_APP_TEMP_DIRECTORY`
   environment variable names, when that folder exists. This is the variable
   `xms.core.filesystem.filesystem.temp_filename()` reads, so a Python app or
   test run that sets it keeps its logs with its other temp files. If the
   folder exists but cannot be written, nothing is logged.
3. The same name in the system temp folder. If that cannot be found either
   (`TMPDIR` names a missing folder, say), nothing is logged.

The default name is chosen once per copy of xmscore, normally at its first
message, so set the variable before then. The file stays open until the log
instance is destroyed, normally when the process exits, so on Windows its
folder cannot be deleted before then. Each Python extension module links
xmscore statically and keeps its own log, so one process may write several
files.

Guarded returns with `XM_ENSURE_TRUE` {#IdiomXmEnsureTrue}
-------------------------------------

`XM_ENSURE_TRUE` and friends combine a precondition check, a log message, and
an early return. Pick the variant that matches the function's return type and
how loud you want a failure to be:

| Macro                                | When the condition is false …                              | Use when |
| ------------------------------------ | ---------------------------------------------------------- | --- |
| `XM_ENSURE_TRUE(x, ret, lvl, msg)`   | logs `msg` at `lvl`, asserts in debug, returns `ret`       | non-`void` function, you want the assertion in debug builds |
| `XM_ENSURE_TRUE_NO_ASSERT(x, ret, lvl, msg)` | same, but never asserts                            | non-`void` function, the failure is *expected* (e.g. user input) |
| `XM_ENSURE_TRUE_VOID(x, lvl, msg)`   | logs `msg` at `lvl`, asserts in debug, returns             | `void` function |
| `XM_ENSURE_TRUE_VOID_NO_ASSERT(x, lvl, msg)` | same, returns, no assert                           | `void` function, expected failure |
| `XM_ENSURE_TRUE_T(x, ret, lvl, msg)` | logs `msg` at `lvl`, asserts in debug, *throws* `ret`      | code path that signals failure by exception |
| `XM_ENSURE_FALSE*`                   | mirrors of the `_TRUE` variants but flip the condition     | when the natural reading is "fail if …" |

Shorter overloads exist (`XM_ENSURE_TRUE(x, ret)`, `XM_ENSURE_TRUE(x)`) that
synthesize a generic message. Prefer the explicit form with a `lvl` and `msg`
when the failure is meaningful to a caller — the message ends up on the error
stack and in the log file.

Long-running operations: `Progress` and `Observer` {#IdiomProgress}
--------------------------------------------------

When a library function does work that can take more than a fraction of a
second, give it a `xms::Progress` instance scoped to the operation:

```cpp
#include <xmscore/misc/Progress.h>

void DoExpensiveWork(const std::vector<int>& items)
{
  xms::Progress prog("Processing items");
  prog.SetItemCount(static_cast<long long>(items.size()));
  for (size_t i = 0; i < items.size(); ++i)
  {
    prog.CurrentItem(static_cast<long long>(i));
    // ... work on items[i] ...
  }
}
```

Constructing the `Progress` pushes a frame onto the global progress stack;
destruction pops it. Callers (UIs, the Python `ProgressListener`) install a
single `xms::ProgressListener` via `Progress::SetListener`; that listener
receives `OnBeginOperationString`, `OnProgressStatus`, `OnUpdateMessage`, and
`OnEndOperation` callbacks for every nested `Progress` instance, identified by
a stack index.

`xms::Observer` is the simpler, single-operation variant of the same
pattern — many older XMS APIs accept a `BSHP<Observer>` directly. Prefer
`Progress`/`ProgressListener` for new code.

Reading and writing the XMS stream format {#IdiomDaStream}
-----------------------------------------

`xms::DaStreamReader` and `xms::DaStreamWriter` read and write the XMS
named-line stream format (used, for example, by `XmUGridUtils` to serialize
unstructured grids). The basic recipe:

```cpp
#include <xmscore/dataio/daStreamIo.h>

bool ReadMyThing(std::istream& in, MyThing& out)
{
  xms::DaStreamReader reader(in);

  std::string version;
  if (!reader.ReadStringLine("version", version))
    return false;

  int count = 0;
  if (!reader.ReadIntLine("count", count))
    return false;

  xms::VecPt3d points;
  if (!reader.ReadVecPt3d("points", points))
    return false;

  out.points = std::move(points);
  return true;
}

void WriteMyThing(std::ostream& os, const MyThing& thing)
{
  xms::DaStreamWriter writer(os);
  writer.WriteStringLine("version", "1");
  writer.WriteIntLine("count", static_cast<int>(thing.points.size()));
  writer.WriteVecPt3d("points", thing.points);
}
```

Each `Read*Line`/`Write*Line` pair handles a single header token plus its
value(s). For vectors, pass `true` to the reader and writer constructors to
emit/parse the payload as a binary block instead of text — useful for large
arrays.

Shared pointers via `BSHP<T>` {#IdiomBshp}
-----------------------------

`BSHP<T>` is a short alias for `boost::shared_ptr<T>` (defined in
`xmscore/misc/boost_defines.h`). The XMS suite uses it pervasively:

```cpp
#include <xmscore/misc/boost_defines.h>

class XmFooImpl;
using XmFoo = xms::XmFooImpl;

BSHP<XmFoo> XmFoo::New()      // factory functions return BSHP<T>
{
  return BSHP<XmFoo>(new XmFooImpl());
}
```

Companion typedefs in the same header:

| Alias  | Expands to                            |
| ------ | ------------------------------------- |
| `BSHP` | `boost::shared_ptr`                   |
| `BSCP` | `boost::scoped_ptr`                   |
| `BWP`  | `boost::weak_ptr`                     |
| `BDPC` | `boost::dynamic_pointer_cast`         |
| `BSPC` | `boost::static_pointer_cast`          |

Use `BSHP` for any object that crosses an XMS library boundary; the rest of
the typedefs are convenience for internal implementation work.

Passing vectors to and from Python {#IdiomPyVectors}
----------------------------------

Bindings convert between Python objects and XMS vectors with the helpers in
`xmscore/python/misc/PyUtils.h`.

**Inputs.** When the argument is a numpy array of the matching dtype, the
`*FromPyIter` converters below read it directly instead of converting element by
element. Any memory order or slicing is accepted. Anything else, including lists
of tuples, goes through the original per-item conversion. So do ndarray
subclasses such as masked arrays (`numpy.ma.MaskedArray`), whose masks a direct
read would drop: a masked element becomes NaN (with a numpy warning) in a float
or point vector, and raises `RuntimeError` in an int vector. A `numpy.memmap` is
a subclass too; pass `numpy.asarray(mm)`, which wraps the same memory without
copying it, to keep it on the fast path.

| Function              | numpy fast path                                  |
| --------------------- | ------------------------------------------------ |
| `VecPt3dFromPyIter`   | float64, shape (N, 3) or (N, 2) (z set to 0)     |
| `VecPt2dFromPyIter`   | float64, shape (N, 2)                            |
| `VecPt3d2dFromPyIter` | each inner item, as for `VecPt3dFromPyIter`      |
| `VecDblFromPyIter`    | float64, 1D                                      |
| `VecFltFromPyIter`    | float32, 1D                                      |
| `VecIntFromPyIter`    | int32 or int64, 1D                               |

An int64 value outside the 32 bit range raises `RuntimeError`, the same error
the per-item path gives. The C++ APIs take `const VecX&`, so one copy into a
`std::vector` remains; passing numpy arrays avoids the much more expensive
per-element Python conversion.

**Outputs.** `PyIterFrom*` copies. When a binding has a vector it no longer
needs (a local or a return value), move it into numpy instead:

```cpp
xms::VecInt cellstream;
self.GetCellCellstream(cell_idx, cellstream);
return xms::PyArrayFromVec(std::move(cellstream));  // no element copy
```

`PyArrayFromVec` (numeric element types only), `PyArrayFromVecPt3d` and
`PyArrayFromVecPt2d` give the vector's buffer to a capsule that numpy frees with
the array. Getters that return a reference to a vector stored in an object
should keep copying with `PyIterFrom*`: a view into that storage would dangle as
soon as the object resized it.

Asserting in tests {#IdiomTestTools}
------------------

Tests built on CxxTest pick up XMS-specific assertion macros from
`xmscore/testing/TestTools.h`. The most common ones:

- `TS_ASSERT_DELTA_VECPT3D(expected, actual, delta)` — point-vector tolerant
  compare, prints which index differs.
- `TS_ASSERT_EQUALS_VEC(expected, actual)` — vector compare with element-level
  diagnostic output on mismatch.
- `TS_ASSERT_TXT_FILES_EQUAL(file1, file2)` — line-by-line file compare with a
  unified-diff-style failure message.
- `TS_ASSERT_STACKED_ERRORS(expected)` — assert that the XmLog error stack
  matches the expected newline-separated string (and clears it).

`TS_ASSERT_STACKED_ERRORS` is the inverse of the `XM_LOG(xmlog::error, …)`
idiom above: tests use it to verify that a code path produced *exactly* the
errors it was supposed to.
