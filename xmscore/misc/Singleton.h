#pragma once
//------------------------------------------------------------------------------
/// \file
/// \brief CRTP Singleton base class used by xmscore singletons (XmLog, etc.).
/// \ingroup misc
/// \copyright (C) Copyright Aquaveo 2018. Distributed under FreeBSD License
/// (See accompanying file LICENSE or https://aqaveo.com/bsd/license.txt)
//------------------------------------------------------------------------------

// 3. Standard Library Headers

// 4. External Library Headers
#include <boost/shared_ptr.hpp>

// 5. Shared Headers

// 6. Non-shared Headers

//----- Namespace declaration --------------------------------------------------

namespace xms
{
////////////////////////////////////////////////////////////////////////////////
/// \class Singleton
/// \brief Base class for classes that follow the singleton pattern.
template <typename T>
class Singleton
{
public:
  //----------------------------------------------------------------------------
  /// \brief Get the instance of the singleton, creating it on first use or
  ///        after it has been deleted.
  /// \return A reference to the instance.
  //----------------------------------------------------------------------------
  static T& Instance()
  {
    // Never null: without a_delete, Instance(bool, T*) always has an instance.
    return *Instance(false);
  } // Instance

  //----------------------------------------------------------------------------
  /// \brief Delete the instance, or make sure there is one.
  ///
  /// To delete the instance prefer Delete(), and to get it prefer Instance().
  /// This overload returns a pointer rather than a reference because after a
  /// delete there is no instance to refer to.
  /// \param a_delete If true delete the instance; the next call creates a new
  ///          one. a_new is ignored.
  /// \param a_new A new pointer to use as the instance when called the first
  ///          time or just after the instance has been deleted; the singleton
  ///          then owns it. Whenever it is not used (an instance exists, or
  ///          a_delete is true) the caller keeps ownership. If null, a
  ///          default-constructed T is created instead.
  /// \return The instance, or nullptr when a_delete is true.
  //----------------------------------------------------------------------------
  static T* Instance(bool a_delete, T* a_new = nullptr)
  {
    // Keep this static here: binaries built against earlier versions of this
    // header inline code that names it as Instance(bool, T*)'s local, and
    // moving it would give them a second, separate instance.
    static boost::shared_ptr<T> theSingleInstance;

    if (a_delete)
    {
      theSingleInstance.reset();
    }
    else if (!theSingleInstance)
    {
      theSingleInstance.reset(a_new ? a_new : new T);
    }
    return theSingleInstance.get();
  } // Instance

  //----------------------------------------------------------------------------
  /// \brief Delete the singleton instance. The next call to Instance() creates
  ///        a new one.
  //----------------------------------------------------------------------------
  static void Delete() { Instance(true); }
}; // class Singleton
////////////////////////////////////////////////////////////////////////////////
/// \class SharedSingleton
/// \brief Singleton which can share the same instance with other singletons.
///
/// This allows a derived instance to be accessed as either the derived type or
/// or as the base type.  A utility may need to access the instance only as a
/// base type, not knowing anything about the derived type, while the calling
/// code may need to access functionality in the derived type.  Create this
/// for the base type and for 1 or more derived types, initializing each to the
/// same instance shared pointer of the most derived type.  Then access that
/// instance through any singleton that has the appropriate type.
template <typename T>
class SharedSingleton
{
public:
  typedef boost::shared_ptr<T> Ptr; ///< Instance pointer

  //----------------------------------------------------------------------------
  /// \brief Get a singleton instance
  /// \param a_new A new pointer to use as the instance when called the first
  ///          time or just after the instance has been deleted.
  /// \param a_delete If true delete the current instance and RETURN AN INVALID
  ///          INSTANCE.
  /// \return A boost::shared_ptr with the instance.
  static Ptr Instance(Ptr a_new = Ptr(), bool a_delete = false)
  {
    static boost::shared_ptr<T> theSingleInstance;

    if (a_delete)
    {
      if (theSingleInstance)
      {
        theSingleInstance.reset();
      }
    }
    else
    {
      // assert((NULL == theSingleInstance) ^ (NULL == a_new)); // init iff not
      // Above commented because need to return whether initialized or not
      if (NULL == theSingleInstance) // init because not
      {
        theSingleInstance = a_new;
      }
    }
    return theSingleInstance;
  } // Instance

  //----------------------------------------------------------------------------
  /// \brief Delete the current instance
  //----------------------------------------------------------------------------
  static void Delete() { Instance(Ptr(), true); }
}; // class SharedSingleton

} // namespace xms
