// *****************************************************************************
//
// Copyright (c) 2022, Pleora Technologies Inc., All rights reserved.
//
// *****************************************************************************

#ifndef __PVSEMAPHORE_H__
#define __PVSEMAPHORE_H__


#include <PvVirtualDeviceLib.h>


class Semaphore;


class PV_VIRTUAL_DEVICE_API PvSemaphore {
public:
    PvSemaphore();
    ~PvSemaphore();

    bool Notify();
    void Abort();
    void Wait();
    void Reset( uint32_t const aTrigCount );

private:
    Semaphore *mThis;
};

#endif // __PVSEMAPHORE_H__
