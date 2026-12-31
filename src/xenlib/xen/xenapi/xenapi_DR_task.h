/*
 * Copyright (c) 2025, Petr Bena <petr@bena.rocks>
 * All rights reserved.
 *
 * Redistribution and use in source and binary forms, with or without
 * modification, are permitted provided that the following conditions are met:
 *
 * 1. Redistributions of source code must retain the above copyright notice,
 *    this list of conditions and the following disclaimer.
 *
 * 2. Redistributions in binary form must reproduce the above copyright notice,
 *    this list of conditions and the following disclaimer in the documentation
 *    and/or other materials provided with the distribution.
 *
 * THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS "AS IS"
 * AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
 * IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE
 * ARE DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT HOLDER OR CONTRIBUTORS BE
 * LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR
 * CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF
 * SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS
 * INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN
 * CONTRACT, STRICT LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE)
 * ARISING IN ANY WAY OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE
 * POSSIBILITY OF SUCH DAMAGE.
 */

#ifndef XENAPI_DR_TASK_H
#define XENAPI_DR_TASK_H

#include <QString>
#include <QStringList>
#include <QVariantMap>
#include "xenlib_global.h"

namespace XenAPI
{
    class Session;

    /**
     * @brief DR_task XenAPI bindings
     *
     * Attaches mirrored storage for disaster recovery, and detaches in the end what no recovered VM uses.
     * Matches C# XenModel/XenAPI/DR_task.cs.
     */
    class XENLIB_EXPORT DR_task
    {
        private:
            DR_task() = delete; // Static-only class

        public:
            /**
             * @brief Look for SRs on a device and attach them to all servers of the pool
             * @param type SR type, for example "lvmoiscsi"
             * @param deviceConfig Where to look
             * @param whitelist The uuids of the SRs to attach; SRs that the pool knows already are left alone
             * @return Task reference; its result is the reference of the DR_task
             */
            static QString async_create(Session* session, const QString& type, const QVariantMap& deviceConfig, const QStringList& whitelist);

            //! Detaches and forgets the SRs that were attached and that no recovered VM uses
            static void destroy(Session* session, const QString& drTask);

            static QVariantMap get_record(Session* session, const QString& drTask);
    };
}

#endif // XENAPI_DR_TASK_H
