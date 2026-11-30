#pragma once
//------------------------------------------------------------------------------
/// \file
/// \brief Routines for creating and writing to logs and stacking errors.
/// \ingroup misc
/// \copyright (C) Copyright Aquaveo 2018. Distributed under FreeBSD License
/// (See accompanying file LICENSE or https://aqaveo.com/bsd/license.txt)
//------------------------------------------------------------------------------

//----- Included files ---------------------------------------------------------
// 1. Standard library headers

// 3. Standard Library Headers
#include <memory>
#include <vector>

// 4. External Library Headers
#include <boost/function.hpp>

// 5. Shared Headers
#include <xmscore/misc/Singleton.h>

// 6. Non-shared Headers

//----- Defines ----------------------------------------------------------------

//------------------------------------------------------------------------------
/// \brief Log message which can have a log type (Debug, Stackable, Gui).
/// \param[in] A: Message type (see `#xmlog::MessageTypeEnum`).
/// \param[in] B: Message to be logged. Gets converted to a std::string.
/// \see xmslog::LogLevelEnum
//------------------------------------------------------------------------------
#if _WIN32 || _WIN64 // WIN
// An odd ball string expansion requirement for the preprocessor
#define XM_UTIL2(line) UTIL##line
#define XM_UTIL(line) XM_UTIL2(line)
#define XM_LOG(A, B)                                      \
  ::xms::XmLog::Instance().Log(__FILE__, __LINE__, A, B); \
  \
static std::string XM_UTIL(__LINE__);                     \
  \
if(XM_UTIL(__LINE__).empty())                             \
  {                                                       \
    XM_UTIL(__LINE__) = xms::g_xmUtil;                    \
  \
}

namespace xms
{
//------------------------------------------------------------------------------
/// \brief Global string that instances of XM_LOG will copy from
//------------------------------------------------------------------------------
extern std::string g_xmUtil;
}
#else // NOT WIN
#define XM_LOG(A, B) ::xms::XmLog::Instance().Log(__FILE__, __LINE__, A, B);
#endif // NOT WIN

//----- Forward declarations ---------------------------------------------------

//----- Namespace declaration --------------------------------------------------

//----- Constants / Enumerations -----------------------------------------------

// Define Severity Levels

/// Severity                                      Details
/// -----------------------------------------------------
/// Info                            Informational message
/// Warning                  Non-critical warning message
/// Error                          Critical error message
/// Debug                   Details of internal operation

///
namespace xmlog
{
/// Log level for XM_LOG
enum MessageTypeEnum {
  info,    ///< Informational message for the user
  warning, ///< Warning message for the user
  error,   ///< Critical error message for the user
  debug    ///< Details of internal operation
};
}

namespace xms
{
/// Callback to return the name of the log file
typedef boost::function<std::string()> XmLogFilenameCallback;

/// Container type used to store log messages
typedef std::vector<std::pair<xmlog::MessageTypeEnum, std::string>> MessageStack;

//----- Structs / Classes ------------------------------------------------------

////////////////////////////////////////////////////////////////////////////////
/// \class XmLog
/// \brief Class for logging messages
////////////////////////////////////////////////////////////////////////////////
class XmLog : public xms::Singleton<XmLog>
{
  /// Allow Singleton access to private members
  friend Singleton<XmLog>;

public:
  ~XmLog();
  /// \brief Append a message at the given log level. a_file/a_line identify
  ///        the call site (use __FILE__/__LINE__ via XM_LOG). The first
  ///        message opens the log file (see LogFilename), which stays open
  ///        until this instance is destroyed, normally when the process exits.
  void Log(const char* const a_file,
           int a_line,
           xmlog::MessageTypeEnum a_level,
           std::string a_message);
  /// \brief Number of stacked messages (info, warning, and error) currently
  ///        held on the message stack. Debug entries are not stacked. Note
  ///        that a non-zero count therefore does not imply that an error
  ///        was logged.
  int ErrCount() const;
  /// \brief Return and clear the stackable error stack as a vector of (level, message) pairs.
  MessageStack GetAndClearStack();
  /// \brief Return and clear the stackable error stack as a single newline-separated string.
  std::string GetAndClearStackStr();
  /// \brief Access the callback that produces the on-disk log file name; assignable to override.
  ///        Each instance calls it once, when it logs its first message, and
  ///        then creates or opens the file; a process that never logs opens
  ///        no file. Set it before anything is logged. It runs with the log's
  ///        lock held, on whichever thread logs first, so it must not log.
  static XmLogFilenameCallback& LogFilenameCallback();
  /// \brief Return the resolved on-disk log file name. XmLog does not create
  ///        the file until a message is logged. Without a callback, the name
  ///        is unique, in the folder XMS_PYTHON_APP_TEMP_DIRECTORY names (a
  ///        relative one is taken from the current working folder), or in the
  ///        system temp folder when that variable is unset, empty or names a
  ///        missing folder. It is empty, and nothing is logged, when the
  ///        system temp folder cannot be found either, and in Emscripten
  ///        builds. Nothing is logged when the folder cannot be written. The
  ///        name is fixed the first time it is needed.
  static std::string LogFilename();

private:
  /// Constructor hidden and not implemented
  XmLog();
  struct Impl;
  /// Implementation pointer
  std::unique_ptr<Impl> m;
}; // class XmLog

//----- Global functions -------------------------------------------------------

} // namespace xms
