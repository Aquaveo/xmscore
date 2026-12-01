//------------------------------------------------------------------------------
/// \file
/// \ingroup misc
/// \copyright (C) Copyright Aquaveo 2018. Distributed under FreeBSD License
/// (See accompanying file LICENSE or https://aqaveo.com/bsd/license.txt)
//------------------------------------------------------------------------------

//----- Included files ---------------------------------------------------------

#include <xmscore/misc/Singleton.h>

//----- Constants / Enums ------------------------------------------------------

//----- Forward declarations ---------------------------------------------------

#ifdef CXX_TEST
//------------------------------------------------------------------------------
// TESTS
//------------------------------------------------------------------------------

#include <xmscore/misc/Singleton.t.h>

namespace
{
////////////////////////////////////////////////////////////////////////////////
/// \class iCountedSingleton
/// \brief A singleton that counts its live instances, so a test can see when
///        Singleton creates and destroys one.
////////////////////////////////////////////////////////////////////////////////
class iCountedSingleton : public xms::Singleton<iCountedSingleton>
{
public:
  /// \brief Count the new instance.
  iCountedSingleton() { ++m_liveCount; }
  /// \brief Stop counting the destroyed instance.
  ~iCountedSingleton() { --m_liveCount; }

  static inline int m_liveCount = 0; ///< Number of instances alive.
}; // class iCountedSingleton
} // namespace

////////////////////////////////////////////////////////////////////////////////
/// \class SingletonUnitTests
/// \brief Tests for Singleton.
////////////////////////////////////////////////////////////////////////////////
//------------------------------------------------------------------------------
/// \brief Start each test with no instance.
//------------------------------------------------------------------------------
void SingletonUnitTests::setUp()
{ iCountedSingleton::Delete(); } // SingletonUnitTests::setUp
//------------------------------------------------------------------------------
/// \brief Instance() creates one instance and returns it on every call.
//------------------------------------------------------------------------------
void SingletonUnitTests::testInstanceCreatesOnce()
{
  iCountedSingleton& first = iCountedSingleton::Instance();
  iCountedSingleton& second = iCountedSingleton::Instance();
  TS_ASSERT_EQUALS(&first, &second);
  TS_ASSERT_EQUALS(1, iCountedSingleton::m_liveCount);
} // SingletonUnitTests::testInstanceCreatesOnce
//------------------------------------------------------------------------------
/// \brief Delete() destroys the instance, and Instance() then makes a new one.
//------------------------------------------------------------------------------
void SingletonUnitTests::testDeleteDestroysInstance()
{
  iCountedSingleton::Instance();
  iCountedSingleton::Delete();
  TS_ASSERT_EQUALS(0, iCountedSingleton::m_liveCount);

  iCountedSingleton::Instance();
  TS_ASSERT_EQUALS(1, iCountedSingleton::m_liveCount);
} // SingletonUnitTests::testDeleteDestroysInstance
//------------------------------------------------------------------------------
/// \brief Instance(true) destroys the instance and returns nullptr, not a
///        reference to a null pointer.
//------------------------------------------------------------------------------
void SingletonUnitTests::testInstanceTrueDeletesAndReturnsNull()
{
  iCountedSingleton::Instance();
  TS_ASSERT(iCountedSingleton::Instance(true) == nullptr);
  TS_ASSERT_EQUALS(0, iCountedSingleton::m_liveCount);

  // Deleting again, with no instance, is harmless.
  TS_ASSERT(iCountedSingleton::Instance(true) == nullptr);
  TS_ASSERT_EQUALS(0, iCountedSingleton::m_liveCount);
} // SingletonUnitTests::testInstanceTrueDeletesAndReturnsNull
//------------------------------------------------------------------------------
/// \brief Instance(false, a_new) adopts a_new when there is no instance, and
///        ignores it when there is one.
//------------------------------------------------------------------------------
void SingletonUnitTests::testInstanceAdoptsNewPointer()
{
  iCountedSingleton* adopted = new iCountedSingleton;
  TS_ASSERT_EQUALS(adopted, iCountedSingleton::Instance(false, adopted));
  TS_ASSERT_EQUALS(adopted, &iCountedSingleton::Instance());

  // Not owned when ignored, so a stack object is safe to pass.
  iCountedSingleton ignored;
  TS_ASSERT_EQUALS(adopted, iCountedSingleton::Instance(false, &ignored));
} // SingletonUnitTests::testInstanceAdoptsNewPointer

#endif // CXX_TEST
