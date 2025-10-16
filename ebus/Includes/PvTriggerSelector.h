// *****************************************************************************
//
// Copyright (c) 2022, Pleora Technologies Inc., All rights reserved.
//
// *****************************************************************************

#ifndef __PVTRIGGERSELECTOR_H__
#define __PVTRIGGERSELECTOR_H__


#include <string>

#include <PvSemaphore.h>


///
/// \brief This class implements a triggering mechanism
///

class PV_VIRTUAL_DEVICE_API IPvTriggerSelector
{
public:
    enum State
    {
        State_Disabled,
        State_Enabled,
        State_Waiting,
        State_Fired,
        State_Aborted
    };

    virtual ~IPvTriggerSelector() {}
    virtual bool PreBufferProcess() = 0;
    virtual void PostBufferProcess() = 0;
    virtual void Start( uint32_t const aHeight ) = 0;
    virtual void Stop() = 0;
    virtual void FireTrigger( State const aState ) = 0;
    virtual void SetMode( bool const aIsEnabled ) = 0;
    virtual bool GetMode() const = 0;
    virtual void SetSource( uint32_t const aSource ) = 0;
    virtual uint32_t GetSource() const = 0;
    virtual std::string GetName() const = 0;
};


// Default base class.
// Use when TriggerMode[TriggerSelector] is set to OFF.
class PV_VIRTUAL_DEVICE_API PvTriggerSelectorDefault
    : public IPvTriggerSelector
{
public:
    PvTriggerSelectorDefault( const char * const aName = "N/A" )
        : mSource( 0 )
        , mState( State_Disabled )
    {
        mName = new std::string( aName );
    }
    virtual ~PvTriggerSelectorDefault() { PVDELETE( mName ); }
    virtual bool PreBufferProcess() override { return true; }
    virtual void PostBufferProcess() override {}
    virtual void Start( uint32_t const aHeight ) override { PVUNREFPARAM( aHeight ); }
    virtual void Stop() override {}
    virtual void FireTrigger( State const aState = State_Fired ) override { PVUNREFPARAM( aState ); }
    virtual void SetMode( bool const aIsEnabled ) override { SetState( aIsEnabled ? State_Enabled : State_Disabled ); }
    virtual bool GetMode() const override { return IsEnabled(); }
    virtual void SetSource( uint32_t const aSource) override { mSource = aSource; }
    virtual uint32_t GetSource() const override { return mSource; }
    virtual std::string GetName() const override { return *mName; }

protected:
    void Wait() { mTrigSem.Wait(); }
    bool Fire() { return mTrigSem.Notify(); }
    void Abort() { mTrigSem.Abort(); }
    void Reset( uint32_t const aTrigCount = 1 ) { mTrigSem.Reset( aTrigCount ); }

    State GetState() const { return mState; }
    void SetState( State const aState ) { mState = aState; }
    bool IsEnabled() const { return State_Disabled != mState; }

private:
    std::string *mName;
    uint32_t mSource;
    PvSemaphore mTrigSem;
    volatile State mState;

};


///
/// Implements AcquisitionStart behavior for TriggerSelector.
///
class PV_VIRTUAL_DEVICE_API PvTriggerSelectorAcquisitionStart
    : public PvTriggerSelectorDefault
{
public:
    PvTriggerSelectorAcquisitionStart( const char * const aName = "AcquisitionStart" )
        : PvTriggerSelectorDefault( aName ) {}
    virtual ~PvTriggerSelectorAcquisitionStart() {}
    bool PreBufferProcess() override
    {
        if ( State_Waiting == GetState() )
        {
            Wait();
            // Check to see if the fire was a result of an fire or abort.
            if ( State_Aborted == GetState() )
            {
                // Skip the processing of buffers.
                return false;
            }

            // AcquisitionStart is a one shot trigger: disarm trigger.
            SetState( State_Enabled );
        }

        return true;
    }

    void Start( uint32_t const aHeight ) override
    {
        PVUNREFPARAM( aHeight );

        // If the trigger is any state other then Disable reset it to Waiting (armed).
        if ( IsEnabled() )
        {
            // Reset the trigger system to forget previous triggers.
            Reset();
            SetState( State_Waiting );
        }
    }

    void Stop() override
    {
        if ( State_Waiting == GetState() )
        {
            Abort();
            SetState( State_Aborted );
        }
    }

    void FireTrigger( IPvTriggerSelector::State const aState ) override
    {
        if ( State_Waiting == GetState() )
        {
            bool const lIsFired = Fire();
            if ( lIsFired )
            {
                SetState( aState );
            }
        }
    }
};


///
/// Implements FrameStart behavior for TriggerSelector.
///
class PV_VIRTUAL_DEVICE_API PvTriggerSelectorFrameStart
    : public PvTriggerSelectorAcquisitionStart
{
public:
    PvTriggerSelectorFrameStart( const char * const aName = "FrameStart" )
        : PvTriggerSelectorAcquisitionStart( aName ) {}
    virtual ~PvTriggerSelectorFrameStart() {}
    bool PreBufferProcess() override
    {
        if ( State_Waiting == GetState() )
        {
            Wait();
            // Check to see if the trigger was a result of an fire or abort.
            if ( State_Aborted == GetState() )
            {
                // Skip the processing of buffers.
                return false;
            }
        }

        return true;
    }

    void PostBufferProcess() override
    {
        // FrameStart is an auto re-arm trigger.
        // If the trigger was Fired, reset it to waiting
        if ( State_Fired == GetState() )
        {
            SetState( State_Waiting );
        }
    }
};


///
/// Implements LineStart behavior for TriggerSelector.
///
class PV_VIRTUAL_DEVICE_API PvTriggerSelectorLineStart
    : public PvTriggerSelectorFrameStart
{
public:
    PvTriggerSelectorLineStart( const char * const aName = "LineStart" )
        : PvTriggerSelectorFrameStart( aName )
        , mTrigCount( 1 ) {}
    ~PvTriggerSelectorLineStart() {}
    void PostBufferProcess() override
    {
        // LineStart is an auto re-arm trigger.
        // If the trigger was Fired, reset it to Waiting.
        if ( State_Fired == GetState() )
        {
            SetState( State_Waiting );
            Reset( mTrigCount );
        }
    }

    void Start( uint32_t const aHeight ) override
    {
        // If the trigger is any state other then Disable reset it to Waiting.
        if ( IsEnabled() )
        {
            // Reset the trigger system to forget previous triggers.
            mTrigCount = aHeight;
            Reset( aHeight );
            SetState( State_Waiting );
        }
    }

private:
    uint32_t mTrigCount;
};

#endif // __PVTRIGGERSELECTOR_H__
