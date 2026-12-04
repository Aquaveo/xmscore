//------------------------------------------------------------------------------
/// \file
/// \brief Routines for creating and writing to logs and stacking errors.
/// \ingroup misc
/// \copyright (C) Copyright Aquaveo 2018. Distributed under FreeBSD License
/// (See accompanying file LICENSE or https://aqaveo.com/bsd/license.txt)
//------------------------------------------------------------------------------

#pragma warning(push)
#pragma warning(disable : 4100) // unreferenced formal parameter
#pragma warning(disable : 4103)
#pragma warning(disable : 4512) // assignment operator could not be generated
#pragma warning(disable : 4701) // potentially uninitialized local variable
#pragma warning(disable : 4244)

//----- Included files ---------------------------------------------------------

// 1. Precompiled header

// 2. My own header
#include <xmscore/misc/XmLog.h>

// 3. Standard library headers
#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <fstream>
#include <optional>
#include <sstream>

// 4. External library headers
#include <chrono>
#include <mutex>
#if defined(_WIN32) || defined(_WIN64)
#include <windows.h>
#endif
#if !defined(__EMSCRIPTEN__)
#include <boost/filesystem.hpp>
#endif

// 5. Shared code headers
#ifdef CXX_TEST
#include <xmscore/testing/TestTools.h>
#endif

// 6. Non-shared code headers

//----- Namespace declaration --------------------------------------------------
#if !defined(__EMSCRIPTEN__)
namespace bfs = boost::filesystem;
#endif

//----- Constants / Enumerations -----------------------------------------------

//----- Forward declarations ---------------------------------------------------

//----- Global variables -------------------------------------------------------
#if _WIN32 || _WIN64 // WIN
namespace xms
{
std::string g_xmUtil;
}
#endif

//----- Structs / Classes ------------------------------------------------------

namespace xmlog
{
//------------------------------------------------------------------------------
/// \brief Return severity level as a string.
/// \param lvl: message type enum.
/// \return severity string.
//------------------------------------------------------------------------------
static const char* iSeverityStr(xmlog::MessageTypeEnum lvl)
{
  static const char* const str[] = {"   info", "warning", "  error", "  debug"};
  if (static_cast<std::size_t>(lvl) < (sizeof(str) / sizeof(*str)))
    return str[lvl];
  return "unknown";
}

} // namespace xmlog

namespace xms
{
//------------------------------------------------------------------------------
/// \brief Return the current process name.
//------------------------------------------------------------------------------
static std::string iProcessName()
{
#if defined(_WIN32) || defined(_WIN64)
  char buf[MAX_PATH];
  DWORD len = GetModuleFileNameA(NULL, buf, MAX_PATH);
  if (len > 0)
    return bfs::path(buf).filename().string();
  return "unknown";
#elif defined(__APPLE__)
  const char* name = getprogname();
  return name ? name : "unknown";
#else
  std::ifstream comm("/proc/self/comm");
  std::string name;
  if (comm && std::getline(comm, name))
    return name;
  return "unknown";
#endif
} // iProcessName
//------------------------------------------------------------------------------
/// \brief Return current local time as a formatted string.
//------------------------------------------------------------------------------
static std::string iTimestamp()
{
  auto now = std::chrono::system_clock::now();
  auto time = std::chrono::system_clock::to_time_t(now);
  struct tm buf;
#if defined(_WIN32) || defined(_WIN64)
  localtime_s(&buf, &time);
#else
  localtime_r(&time, &buf);
#endif
  char timeBuf[32];
  std::strftime(timeBuf, sizeof(timeBuf), "%Y-%m-%d %H:%M:%S", &buf);
  return timeBuf;
} // iTimestamp

#if !defined(__EMSCRIPTEN__)
namespace
{
//------------------------------------------------------------------------------
/// \brief Return the value of an environment variable.
///
/// On Windows this reads the process environment, not the C runtime's copy:
/// a statically linked runtime takes its copy when the module loads, so it
/// would miss a value Python sets afterwards.
/// \param a_name: The variable's name.
/// \return The value, or std::nullopt when the variable is not set.
//------------------------------------------------------------------------------
std::optional<std::string> iEnvironmentVariable(const char* a_name)
{
#if defined(_WIN32) || defined(_WIN64)
  // With no buffer, the size needed including the terminating null; 0 when
  // the variable is not set.
  const DWORD size = GetEnvironmentVariableA(a_name, nullptr, 0);
  if (size == 0)
    return std::nullopt;
  std::string value(size, '\0');
  const DWORD length = GetEnvironmentVariableA(a_name, &value[0], size);
  if (length >= size)
    return std::nullopt; // the value grew between the two calls
  value.resize(length);
  return value;
#else
  const char* value = std::getenv(a_name);
  if (value == nullptr)
    return std::nullopt;
  return std::string(value);
#endif
} // iEnvironmentVariable
//------------------------------------------------------------------------------
/// \brief Return the folder the default log file goes in: the one
///        XMS_PYTHON_APP_TEMP_DIRECTORY names when it exists, made absolute,
///        otherwise the system temp folder. See XmLog::LogFilename.
/// \return The folder, or an empty path when the system temp folder cannot be
///         found either (TMPDIR names a missing folder, say).
//------------------------------------------------------------------------------
bfs::path iLogDirectory()
{
  const std::optional<std::string> value = iEnvironmentVariable("XMS_PYTHON_APP_TEMP_DIRECTORY");
  boost::system::error_code ec;
  if (value && !value->empty() && bfs::is_directory(*value, ec))
  {
    const bfs::path dir(*value);
    if (dir.is_absolute())
      return dir;
    // The log's name is kept for the life of the process, so fix a relative
    // folder now, against the current working folder.
    const bfs::path cwd = bfs::current_path(ec);
    if (!ec)
      return cwd / dir;
  }
  // Not the throwing overload: this runs inside Log, which must not throw
  // because of where the log goes.
  boost::system::error_code tempError;
  const bfs::path temp = bfs::temp_directory_path(tempError);
  return tempError ? bfs::path() : temp;
} // iLogDirectory
//------------------------------------------------------------------------------
/// \brief Return a new unique name for the default log file, in iLogDirectory.
/// \return The name, or an empty string when there is no folder or no unique
///         name can be made; then nothing is logged.
//------------------------------------------------------------------------------
std::string iDefaultLogPath()
{
  const bfs::path dir = iLogDirectory();
  if (dir.empty())
    return std::string();
  boost::system::error_code ec;
  const bfs::path name = bfs::unique_path("%%%%-%%%%-%%%%-%%%%", ec);
  if (ec)
    return std::string();
  return (dir / name).string() + "debug.log";
} // iDefaultLogPath

} // unnamed namespace
#endif

/// Callback to return the name of the log file
static XmLogFilenameCallback fg_logFilenameCallback;

////////////////////////////////////////////////////////////////////////////////
/// \class XmLog::Impl
/// \brief implementation of XmLog
////////////////////////////////////////////////////////////////////////////////
struct XmLog::Impl
{
  Impl()
  : m_firstRun(true)
  {
  }

  /// Stack of messages that can be shown at a later time
  MessageStack m_stackedMessages;
  /// Used to write "Start Log" the first time something is logged
  bool m_firstRun;
  /// Mutex for thread-safe file writes
  std::mutex m_mutex;
  /// Log file handle (using FILE* to avoid std::ostream locale issues in shared libraries)
  FILE* m_logFile = nullptr;
  /// Set once OpenLogFile has run, so a failed open is not retried per message
  bool m_openAttempted = false;

  void OpenLogFile();
  void StackedErrToStream(std::ostream& a_os);
};

//----- Internal function prototypes -------------------------------------------

//----- Function definitions ---------------------------------------------------

////////////////////////////////////////////////////////////////////////////////
/// \class XmLog
/// \brief
////////////////////////////////////////////////////////////////////////////////
//------------------------------------------------------------------------------
/// \brief constructor
///
/// Does not open the log file: Log opens it on the first message, so a
/// process that only queries the error stack leaves no empty file behind.
//------------------------------------------------------------------------------
XmLog::XmLog()
: Singleton()
, m(new Impl())
{
} // XmLog::XmLog
//------------------------------------------------------------------------------
/// \brief destructor
//------------------------------------------------------------------------------
XmLog::~XmLog()
{
  if (m->m_logFile)
  {
    std::fclose(m->m_logFile);
    m->m_logFile = nullptr;
  }
}
//------------------------------------------------------------------------------
/// \brief    Logs
/// \param    a_file    Source file name
/// \param    a_line    line number in source file name
/// \param    a_level   Lowest Severity level of the logged item
/// \param    a_message Message to log
//------------------------------------------------------------------------------
void XmLog::Log(const char* const a_file,
                int a_line,
                xmlog::MessageTypeEnum a_level,
                std::string a_message)
{
  if (m->m_firstRun)
  {
    m->m_firstRun = false;
    // Mark where this instance's messages begin in the log
    XM_LOG(xmlog::debug, "Start Log");
  }

  if (a_level != xmlog::debug)
  {
    m->m_stackedMessages.push_back(std::make_pair(a_level, a_message));
  }

  {
    std::lock_guard<std::mutex> lock(m->m_mutex);
    m->OpenLogFile();
    if (m->m_logFile)
    {
      std::string ts = iTimestamp();
      std::string proc = iProcessName();
      std::fprintf(m->m_logFile, "[%s][%s][%s:%s:%d]: %s\n",
                   xmlog::iSeverityStr(a_level), ts.c_str(), proc.c_str(),
                   a_file, a_line, a_message.c_str());
      std::fflush(m->m_logFile);
    }
  }
} // XmLog::Log
//------------------------------------------------------------------------------
/// \brief Returns the current count of the error stack
/// \return Current count of the error stack.
//------------------------------------------------------------------------------
int XmLog::ErrCount() const
{
  return (int)m->m_stackedMessages.size();
} // XmLog::ErrCount
//------------------------------------------------------------------------------
/// \brief Clears the error stack and returns its contents as a string.
/// \return Contents of the error stack as a string.
//------------------------------------------------------------------------------
std::string XmLog::GetAndClearStackStr()
{
  std::stringstream ss;
  m->StackedErrToStream(ss);
  return ss.str();
} // XmLog::GetAndClearStackStr
//------------------------------------------------------------------------------
/// \brief Returns a copy of the error stack before clearing it
/// \return MessageStack.
//------------------------------------------------------------------------------
MessageStack XmLog::GetAndClearStack()
{
  MessageStack messages = m->m_stackedMessages;
  m->m_stackedMessages.clear();
  return messages;
} // XmLog::GetAndClearStack
//------------------------------------------------------------------------------
/// \brief Set the callback that returns the log filename.
///
/// Static so it can be set before the singleton exists and survives
/// Instance(true). An instance calls it once, when it logs its first message,
/// so set it BEFORE anything is logged.
/// \return The callback.
//------------------------------------------------------------------------------
XmLogFilenameCallback& XmLog::LogFilenameCallback()
{
  return fg_logFilenameCallback;
} // XmLog::LogFilenameCallback
//------------------------------------------------------------------------------
/// \brief Return the name of the log file.
///
/// Static so it can be called without an instance. Returns what
/// LogFilenameCallback returns, if one is set. Otherwise returns a unique name
/// in the folder XMS_PYTHON_APP_TEMP_DIRECTORY names (a relative one is taken
/// from the current working folder), or in the system temp folder when that
/// variable is unset, empty, or names a folder that does not exist. If the
/// folder exists but cannot be written, nothing is logged. If the system temp
/// folder cannot be found either, the name is empty and nothing is logged. The
/// default name is chosen the first time it is needed (normally when the first
/// message is logged) and kept for the life of this copy of xmscore, so set
/// the variable before then. Emscripten builds have no default name and write
/// no log.
/// \return The name of the log file.
//------------------------------------------------------------------------------
std::string XmLog::LogFilename()
{
  if (!LogFilenameCallback().empty())
  {
    return LogFilenameCallback()(); // Call the callback function
  }
#if defined(__EMSCRIPTEN__)
  return std::string();
#else
  // A function-local static is initialized once, even when several threads
  // call this at the same time.
  static const std::string fg_logPath = iDefaultLogPath();
  return fg_logPath;
#endif
} // XmLog::LogFilename
//------------------------------------------------------------------------------
/// \brief Open the log file the first time it is needed. Call with m_mutex
///        held.
///
/// Opening on the first message rather than in the constructor means a
/// process that never logs (it only calls ErrCount or GetAndClearStack)
/// creates no file.
//------------------------------------------------------------------------------
void XmLog::Impl::OpenLogFile()
{
  if (m_openAttempted)
    return;
  m_openAttempted = true;
  std::string filename = XmLog::LogFilename();
  if (!filename.empty())
  {
    m_logFile = std::fopen(filename.c_str(), "a");
  }
} // XmLog::Impl::OpenLogFile
//------------------------------------------------------------------------------
/// \brief Sends error stack to passed stream. Formats for dialog box
/// \param a_os: The stream.
//------------------------------------------------------------------------------
void XmLog::Impl::StackedErrToStream(std::ostream& a_os)
{
  if (m_stackedMessages.size() > 0)
  {
    for (auto it = m_stackedMessages.begin(); it != m_stackedMessages.end(); it++)
    {
      a_os << "---" << it->second << "\n"
           << "\n";
    }
    m_stackedMessages.clear();
  }
} // XmLog::StackedErrToStream

} // namespace xms

#ifdef CXX_TEST
///////////////////////////////////////////////////////////////////////////////
// TESTS
///////////////////////////////////////////////////////////////////////////////

#include <xmscore/misc/XmLog.t.h>

namespace xms
{ // unnamed namespace

//------------------------------------------------------------------------------
/// \brief Run debug log test.
//------------------------------------------------------------------------------
void iTest_XM_LOG_debug()
{
  XM_LOG(xmlog::debug, "Debug Log Test");

  std::ifstream t(XmLog::LogFilename());
  std::string str;

  t.seekg(0, std::ios::end);
  str.reserve((int)t.tellg());
  t.seekg(0, std::ios::beg);

  str.assign((std::istreambuf_iterator<char>(t)), std::istreambuf_iterator<char>());
  TS_ASSERT(str.find("  debug]") != std::string::npos);
  TS_ASSERT(str.find("Start Log") != std::string::npos);
  TS_ASSERT(str.find("Debug Log Test") != std::string::npos);
}
//------------------------------------------------------------------------------
/// \brief Run stackable log test.
//------------------------------------------------------------------------------
void iTest_XM_LOG_stackable()
{
  XM_LOG(xmlog::info, "Stackable Log Test");

  std::ifstream t(XmLog::LogFilename());
  std::string str;

  t.seekg(0, std::ios::end);
  str.reserve((int)t.tellg());
  t.seekg(0, std::ios::beg);

  str.assign((std::istreambuf_iterator<char>(t)), std::istreambuf_iterator<char>());

  TS_ASSERT(str.find("  debug]") != std::string::npos);
  TS_ASSERT(str.find("Start Log") != std::string::npos);
  TS_ASSERT(str.find("Stackable Log Test") != std::string::npos);
}
//------------------------------------------------------------------------------
/// \brief Run GUI log test.
//------------------------------------------------------------------------------
void iTest_XM_LOG_gui()
{
  XM_LOG(xmlog::error, "Test Log");
}

#if !defined(__EMSCRIPTEN__)
namespace
{
//------------------------------------------------------------------------------
/// \brief Sets an environment variable for the life of the object, then puts
///        back the value it had, or removes it if it was not set.
//------------------------------------------------------------------------------
class iScopedEnvironmentVariable
{
public:
  /// \brief Set the variable, remembering its current value.
  /// \param a_name: The variable's name.
  /// \param a_value: The value to set; std::nullopt removes the variable.
  iScopedEnvironmentVariable(const char* a_name, const std::optional<std::string>& a_value)
  : m_name(a_name)
  , m_previous(iEnvironmentVariable(a_name))
  { Set(a_value); }
  /// \brief Put back the value the variable had before.
  ~iScopedEnvironmentVariable() { Set(m_previous); }
  iScopedEnvironmentVariable(const iScopedEnvironmentVariable&) = delete;
  iScopedEnvironmentVariable& operator=(const iScopedEnvironmentVariable&) = delete;

private:
  /// \brief Set the variable, or remove it when a_value is std::nullopt.
  /// \param a_value: The value.
  void Set(const std::optional<std::string>& a_value)
  {
#if defined(_WIN32) || defined(_WIN64)
    // The process environment, which iEnvironmentVariable reads
    SetEnvironmentVariableA(m_name.c_str(), a_value ? a_value->c_str() : nullptr);
#else
    if (a_value)
      setenv(m_name.c_str(), a_value->c_str(), 1);
    else
      unsetenv(m_name.c_str());
#endif
  }

  std::string m_name;                    ///< The variable's name
  std::optional<std::string> m_previous; ///< Its value before; std::nullopt if not set
};
//------------------------------------------------------------------------------
/// \brief Logs to the file a callback names for the life of the object, then
///        puts back the previous callback. Each change drops the current
///        instance, so the next message opens the file the callback then
///        names, and the destructor closes this object's file.
//------------------------------------------------------------------------------
class iScopedLogFilenameCallback
{
public:
  /// \brief Set the callback, remembering the current one.
  /// \param a_callback: The callback to log with.
  explicit iScopedLogFilenameCallback(const XmLogFilenameCallback& a_callback)
  : m_previous(XmLog::LogFilenameCallback())
  {
    XmLog::LogFilenameCallback() = a_callback;
    // Drop the current instance, which may already have opened the default
    // log. The reference Instance(true) returns is invalid and must not be used.
    XmLog::Instance(true);
  }
  /// \brief Close this object's file and put back the previous callback.
  ~iScopedLogFilenameCallback()
  {
    XmLog::Instance(true);
    XmLog::LogFilenameCallback() = m_previous;
  }
  iScopedLogFilenameCallback(const iScopedLogFilenameCallback&) = delete;
  iScopedLogFilenameCallback& operator=(const iScopedLogFilenameCallback&) = delete;

private:
  XmLogFilenameCallback m_previous; ///< The callback before; may be empty
};

} // unnamed namespace
#endif

} // xms namespace

////////////////////////////////////////////////////////////////////////////////
/// \class XmLogUnitTests
/// \brief Tests for XmLog.
////////////////////////////////////////////////////////////////////////////////
//------------------------------------------------------------------------------
/// \brief Test XM_LOG.
//------------------------------------------------------------------------------
void XmLogUnitTests::testAll()
{
  // Uncomment these to test but then comment them out again because we don't
  // want them to run every time

  // xms::iTest_XM_LOG_debug();
  // xms::iTest_XM_LOG_stackable();
  // xms::iTest_XM_LOG_gui();
}
//------------------------------------------------------------------------------
/// \brief Querying the log does not create its file; the first message does.
//------------------------------------------------------------------------------
void XmLogUnitTests::testFileOpenedOnFirstMessage()
{
#if !defined(__EMSCRIPTEN__)
  using namespace xms;
  const bfs::path path = bfs::temp_directory_path() / bfs::unique_path("xmlog-%%%%-%%%%-test.log");
  {
    // The previous log comes back for the tests that follow, even if this
    // test throws.
    iScopedLogFilenameCallback logToPath([path]() { return path.string(); });

    XmLog::Instance().ErrCount();
    XmLog::Instance().GetAndClearStackStr();
    TS_ASSERT(!bfs::exists(path));

    XM_LOG(xmlog::debug, "First message");
    TS_ASSERT(bfs::exists(path));
    std::ifstream in(path.string());
    std::string contents((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    TS_ASSERT(contents.find("Start Log") != std::string::npos);
    TS_ASSERT(contents.find("First message") != std::string::npos);
  }

  boost::system::error_code ignored;
  bfs::remove(path, ignored); // a leftover temp file is not a test failure
#endif
} // XmLogUnitTests::testFileOpenedOnFirstMessage
//------------------------------------------------------------------------------
/// \brief The default log goes in the folder XMS_PYTHON_APP_TEMP_DIRECTORY
///        names when that folder exists, otherwise in the system temp folder.
//------------------------------------------------------------------------------
void XmLogUnitTests::testLogDirectoryFromEnvironment()
{
#if !defined(__EMSCRIPTEN__)
  const char* const name = "XMS_PYTHON_APP_TEMP_DIRECTORY";
  const bfs::path systemTemp = bfs::temp_directory_path();
  const bfs::path existing = systemTemp / bfs::unique_path("xmlog-dir-%%%%-%%%%");
  const bfs::path missing = systemTemp / bfs::unique_path("xmlog-missing-%%%%-%%%%");
  bfs::create_directory(existing);

  {
    xms::iScopedEnvironmentVariable var(name, existing.string());
    TS_ASSERT_EQUALS(existing.string(), xms::iLogDirectory().string());
    const bfs::path logPath(xms::iDefaultLogPath());
    TS_ASSERT_EQUALS(existing.string(), logPath.parent_path().string());
  }
  {
    // A relative folder is taken from the current working folder
    xms::iScopedEnvironmentVariable var(name, std::string("."));
    TS_ASSERT_EQUALS((bfs::current_path() / ".").string(), xms::iLogDirectory().string());
  }
  {
    xms::iScopedEnvironmentVariable var(name, missing.string());
    TS_ASSERT_EQUALS(systemTemp.string(), xms::iLogDirectory().string());
  }
  {
    xms::iScopedEnvironmentVariable var(name, std::string());
    TS_ASSERT_EQUALS(systemTemp.string(), xms::iLogDirectory().string());
  }
  {
    xms::iScopedEnvironmentVariable var(name, std::nullopt);
    TS_ASSERT_EQUALS(systemTemp.string(), xms::iLogDirectory().string());
  }

  boost::system::error_code ignored;
  bfs::remove(existing, ignored); // a leftover temp folder is not a test failure
#endif
} // XmLogUnitTests::testLogDirectoryFromEnvironment
//------------------------------------------------------------------------------
/// \brief The default log folder and name are empty, rather than throwing,
///        when the system temp folder is missing.
//------------------------------------------------------------------------------
void XmLogUnitTests::testNoDefaultLogWithoutTempFolder()
{
// POSIX only: there the system temp folder comes from TMPDIR first. On
// Windows, boost reads TMP and TEMP from the C runtime's environment, which
// iScopedEnvironmentVariable does not change, and falls back to the Windows
// folder's Temp without checking that it exists.
#if !defined(__EMSCRIPTEN__) && !defined(_WIN32) && !defined(_WIN64)
  const bfs::path missing =
    bfs::temp_directory_path() / bfs::unique_path("xmlog-missing-%%%%-%%%%");
  xms::iScopedEnvironmentVariable xmsVar("XMS_PYTHON_APP_TEMP_DIRECTORY", std::nullopt);
  xms::iScopedEnvironmentVariable tmpVar("TMPDIR", missing.string());
  TS_ASSERT(xms::iLogDirectory().empty());
  TS_ASSERT(xms::iDefaultLogPath().empty());
#endif
} // XmLogUnitTests::testNoDefaultLogWithoutTempFolder
#endif

#pragma warning(pop)
