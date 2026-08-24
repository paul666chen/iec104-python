/*
 *  cs101_master_connection.c
 *
 *  Copyright 2017 MZ Automation GmbH
 *
 *  This file is part of lib60870-C
 *
 *  lib60870-C is free software: you can redistribute it and/or modify
 *  it under the terms of the GNU General Public License as published by
 *  the Free Software Foundation, either version 3 of the License, or
 *  (at your option) any later version.
 *
 *  lib60870-C is distributed in the hope that it will be useful,
 *  but WITHOUT ANY WARRANTY; without even the implied warranty of
 *  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 *  GNU General Public License for more details.
 *
 *  You should have received a copy of the GNU General Public License
 *  along with lib60870-C.  If not, see <http://www.gnu.org/licenses/>.
 *
 *  See COPYING file for the complete license text.
 */

#include "iec60870_slave.h"

bool
IMasterConnection_isReady(IMasterConnection self)
{
    return self->isReady(self);
}

bool
IMasterConnection_sendASDU(IMasterConnection self, CS101_ASDU asdu)
{
    return self->sendASDU(self, asdu);
}

bool
IMasterConnection_sendASDUEx(IMasterConnection self, CS101_ASDU asdu, bool bypassQueue)
{
    if (self->sendASDUEx)
        return self->sendASDUEx(self, asdu, bypassQueue);
    else
        return self->sendASDU(self, asdu);
}

bool
IMasterConnection_sendACT_CON(IMasterConnection self, CS101_ASDU asdu, bool negative)
{
    return self->sendACT_CON(self, asdu, negative);
}

bool
IMasterConnection_sendACT_TERM(IMasterConnection self, CS101_ASDU asdu)
{
    return self->sendACT_TERM(self, asdu);
}

CS101_AppLayerParameters
IMasterConnection_getApplicationLayerParameters(IMasterConnection self)
{
    return self->getApplicationLayerParameters(self);
}

void
IMasterConnection_close(IMasterConnection self)
{
    if (self->close)
        self->close(self);
}

int
IMasterConnection_getPeerAddress(IMasterConnection self, char* addrBuf, int addrBufSize)
{
    if (self->getPeerAddress)
        return self->getPeerAddress(self, addrBuf, addrBufSize);
    else
        return 0;
}

int
IMasterConnection_getLocalAddress(IMasterConnection self, char* addrBuf, int addrBufSize)
{
    if (self->getLocalAddress)
        return self->getLocalAddress(self, addrBuf, addrBufSize);
    else
        return 0;
}

uint64_t
IMasterConnection_getConnectionId(IMasterConnection self)
{
    if (self->getConnectionId)
        return self->getConnectionId(self);
    else
        return 0;
}

PeerConnectionCloseReason
IMasterConnection_getCloseReason(IMasterConnection self)
{
    if (self->getCloseReason)
        return self->getCloseReason(self);
    else
        return PEER_CONNECTION_CLOSE_UNKNOWN;
}

bool
IPeerConnection_isReady(IPeerConnection self)
{
    if (self->isReady)
        return self->isReady(self);

    return false;
}

bool
IPeerConnection_sendASDU(IPeerConnection self, CS101_ASDU asdu)
{
    if (self->sendASDU)
        return self->sendASDU(self, asdu);

    return false;
}

bool
IPeerConnection_sendACT_CON(IPeerConnection self, CS101_ASDU asdu, bool negative)
{
    if (self->sendACT_CON)
        return self->sendACT_CON(self, asdu, negative);
    else
        return false;
}

bool
IPeerConnection_sendACT_TERM(IPeerConnection self, CS101_ASDU asdu)
{
    if (self->sendACT_TERM)
        return self->sendACT_TERM(self, asdu);
    else
        return false;
}

CS101_AppLayerParameters
IPeerConnection_getApplicationLayerParameters(IPeerConnection self)
{
    return self->getApplicationLayerParameters(self);
}

void
IPeerConnection_close(IPeerConnection self)
{
    if (self->close)
        self->close(self);
}

int
IPeerConnection_getPeerAddress(IPeerConnection self, char* addrBuf, int addrBufSize)
{
    if (self->getPeerAddress)
        return self->getPeerAddress(self, addrBuf, addrBufSize);
    else
        return 0;
}
