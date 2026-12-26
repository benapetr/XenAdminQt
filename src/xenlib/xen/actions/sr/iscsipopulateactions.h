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

#ifndef ISCSIPOPULATEACTIONS_H
#define ISCSIPOPULATEACTIONS_H

#include "../../asyncoperation.h"
#include <QList>
#include <QVariantList>
#include <QVariantMap>

//! What a scan for the contents of an iSCSI target needs
struct XENLIB_EXPORT IscsiTarget
{
    static const quint16 DEFAULT_PORT = 3260;

    QString host;
    quint16 port = DEFAULT_PORT;
    QString chapUsername; //!< Empty without CHAP
    QString chapPassword;

    //! Reads "host", "host:port", "[ipv6]:port" or a plain IPv6 address. Returns false if there is no host or the port is wrong
    static bool Parse(const QString& text, QString& host, quint16& port);
};

//! C# IScsiIqnInfo
struct XENLIB_EXPORT IscsiIqnInfo
{
    QString targetIQN;
    QString ipAddress; //!< Of this IQN, which can differ from the scanned one
    quint16 port = IscsiTarget::DEFAULT_PORT;
};

//! C# ISCSIInfo
struct XENLIB_EXPORT IscsiLunInfo
{
    int lunId = -1; //!< -1 if unknown. The SCSI ID is what identifies the LUN
    QString scsiId;
    QString vendor;
    QString serial;
    qint64 size = -1; //!< -1 if unknown
};

/*!
 * \brief Asks the pool coordinator what is on an iSCSI target
 *
 * The storage driver for LVM has no call for that. If a parameter is missing, it lists the choices in the error it
 * returns. C# gets that from SR.create, but SR.probe returns the same (Xen Orchestra uses it) and can't create anything.
 * The driver for gfs2 has SR.probe_ext.
 */
class XENLIB_EXPORT IscsiPopulateAction : public AsyncOperation
{
    protected:
        IscsiPopulateAction(XenConnection* connection, const QString& title, const IscsiTarget& target, const QString& srType);

        bool isGfs2() const { return this->m_srType == "gfs2"; }
        //! Returns the XML from the expected error. Everything else, including other errors, is thrown
        QString probeToFail(QVariantMap deviceConfig, const QStringList& expectedErrors, const QString& nothingFound);
        QVariantList probeExt(QVariantMap deviceConfig);
        [[noreturn]] void throwBadResponse() const;

        const IscsiTarget m_target;

    private:
        QString coordinatorRef() const;
        void addTarget(QVariantMap& deviceConfig) const;

        const QString m_srType;
};

/*!
 * \brief Lists the IQNs on an iSCSI target
 * C# ISCSIPopulateIQNsAction and Gfs2PopulateIQNsAction
 */
class XENLIB_EXPORT IscsiPopulateIqnsAction : public IscsiPopulateAction
{
    public:
        IscsiPopulateIqnsAction(XenConnection* connection, const IscsiTarget& target, const QString& srType);

        QList<IscsiIqnInfo> GetIqns() const { return this->m_iqns; }

    protected:
        void run() override;

    private:
        QList<IscsiIqnInfo> m_iqns;
};

/*!
 * \brief Lists the LUNs of an IQN
 * C# ISCSIPopulateLunsAction and Gfs2PopulateLunsAction
 */
class XENLIB_EXPORT IscsiPopulateLunsAction : public IscsiPopulateAction
{
    public:
        IscsiPopulateLunsAction(XenConnection* connection, const IscsiTarget& target, const QString& targetIQN, const QString& srType);

        QList<IscsiLunInfo> GetLuns() const { return this->m_luns; }

    protected:
        void run() override;

    private:
        const QString m_targetIQN;
        QList<IscsiLunInfo> m_luns;
};

#endif // ISCSIPOPULATEACTIONS_H
