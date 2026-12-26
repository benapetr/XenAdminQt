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

#include "srprobeaction.h"
#include "../../failure.h"
#include "../../xenapi/xenapi_SR.h"
#include <QXmlStreamReader>

using namespace XenAPI;

SrProbeAction::SrProbeAction(XenConnection* connection,
                             Host* host,
                             const QString& srType,
                             const QVariantMap& deviceConfig,
                             const QVariantMap& smConfig,
                             QObject* parent)
    : AsyncOperation(connection,
                     QString("Scanning for %1 SRs").arg(srType),
                     QString("Scanning storage..."),
                     true,
                     parent),
      m_host(host),
      m_srType(srType),
      m_deviceConfig(deviceConfig),
      m_smConfig(smConfig)
{
    // Build descriptive description based on SR type and target
    QString target;
    if (srType == "nfs")
    {
        target = deviceConfig.value("server").toString();
    } else if (srType == "lvmoiscsi")
    {
        target = deviceConfig.value("target").toString();
    } else if (srType == "lvmohba" || srType == "lvmofcoe")
    {
        target = deviceConfig.contains("device")
                     ? deviceConfig.value("device").toString()
                     : deviceConfig.value("SCSIid").toString();
    } else if (srType == "gfs2")
    {
        target = deviceConfig.contains("target")
                     ? deviceConfig.value("target").toString()
                     : deviceConfig.value("SCSIid").toString();
    } else
    {
        target = "server";
    }

    this->SetDescription(QString("Scanning %1 storage on %2").arg(srType).arg(target));
    this->AddApiMethodToRoleCheck(srType == "gfs2" ? "SR.probe_ext" : "SR.probe");
}

void SrProbeAction::run()
{
    if (!this->m_host)
    {
        this->setError("No host specified for SR probe");
        return;
    }

    try
    {
        if (this->m_srType == "gfs2")
        {
            // GFS2 uses probe_ext (synchronous, returns structured data)
            try
            {
                this->m_discoveredSRs = SrProbeAction::parseProbeResults(XenAPI::SR::probe_ext(this->GetSession(),
                                                                                               this->m_host->OpaqueRef(),
                                                                                               this->m_deviceConfig,
                                                                                               this->m_srType,
                                                                                               this->m_smConfig));
            } catch (const Failure& failure)
            {
                // Its text is for the user and may not have the codes
                const QStringList& error = failure.errorDescription();

                // Ignore expected gfs2 failures (CA-335356, CA-337280)
                if ((error.value(0).startsWith("SR_BACKEND_FAILURE") && error.value(1) == "DeviceNotFoundException") ||
                    (error.size() > 1 && error.value(0) == "ISCSILogin" &&
                     this->m_deviceConfig.contains("chapuser") &&
                     this->m_deviceConfig.contains("chappassword")))
                {
                    // Expected failure - return empty list
                    this->m_discoveredSRs = QVariantList();
                } else
                {
                    throw; // Re-throw unexpected errors
                }
            }
        } else
        {
            // Other SR types use async_probe (returns XML)
            QString taskRef = XenAPI::SR::async_probe(this->GetSession(),
                                                      this->m_host->OpaqueRef(),
                                                      this->m_deviceConfig,
                                                      this->m_srType,
                                                      this->m_smConfig);

            // Poll task to completion
            this->pollToCompletion(taskRef, 0, 100);

            // Parse XML GetResult
            QString xmlResult = this->GetResult();
            this->m_discoveredSRs = this->parseSRListXML(xmlResult);
        }

        this->SetDescription("SR scan successful");

    } catch (const std::exception& e)
    {
        this->setError(QString("Failed to probe for SRs: %1").arg(e.what()));
    }
}

QVariantList SrProbeAction::parseProbeResults(const QVariantList& probeResults)
{
    // C# SR.ParseSRList: what was found is in "sr", which is empty for a place without an SR
    QVariantList result;
    for (const QVariant& entry : probeResults)
    {
        const QVariantMap probeResult = entry.toMap();
        QVariantMap sr = probeResult.value("sr").toMap();
        if (sr.isEmpty())
            continue;

        sr["configuration"] = probeResult.value("configuration").toMap();
        result.append(sr);
    }
    return result;
}

QVariantList SrProbeAction::parseSRListXML(const QString& xml)
{
    /*
     * Parse SR probe XML format (from C# SR.ParseSRListXML):
     *
     * <SRlist>
     *   <SR>
     *     <UUID>12345678-1234-1234-1234-123456789abc</UUID>
     *     <NameLabel>My Storage</NameLabel>
     *     <NameDescription>Description</NameDescription>
     *     <TotalSpace>1099511627776</TotalSpace>
     *     <FreeSpace>549755813888</FreeSpace>
     *     <Aggregated>true</Aggregated>
     *     <PoolMetadataDetected>false</PoolMetadataDetected>
     *   </SR>
     *   ...
     * </SRlist>
     */

    QVariantList result;
    QXmlStreamReader reader(xml);
    QVariantMap currentSR;

    while (!reader.atEnd())
    {
        reader.readNext();

        if (reader.isStartElement())
        {
            const QString elementName = reader.name().toString().toLower();

            if (elementName == "sr")
            {
                // Start of new SR record
                currentSR.clear();
            } else if (elementName == "uuid")
            {
                currentSR["uuid"] = reader.readElementText();
            } else if (elementName == "namelabel" || elementName == "name_label")
            {
                currentSR["name_label"] = reader.readElementText();
            } else if (elementName == "namedescription" || elementName == "name_description")
            {
                currentSR["name_description"] = reader.readElementText();
            } else if (elementName == "totalspace")
            {
                currentSR["total_space"] = reader.readElementText().toLongLong();
            } else if (elementName == "freespace")
            {
                currentSR["free_space"] = reader.readElementText().toLongLong();
            } else if (elementName == "size")
            {
                currentSR["total_space"] = reader.readElementText().toLongLong();
            } else if (elementName == "aggregate")
            {
                currentSR["aggregated"] = !reader.readElementText().trimmed().isEmpty();
            } else if (elementName == "aggregated")
            {
                currentSR["aggregated"] = (reader.readElementText().toLower() == "true");
            } else if (elementName == "poolmetadatadetected" || elementName == "pool_metadata_detected")
            {
                currentSR["pool_metadata_detected"] = (reader.readElementText().toLower() == "true");
            }
        } else if (reader.isEndElement() && reader.name().toString().toLower() == "sr")
        {
            // End of SR record - add to list if it has a UUID
            if (!currentSR.isEmpty() && currentSR.contains("uuid"))
            {
                result.append(currentSR);
            }
        }
    }

    if (reader.hasError())
    {
        throw std::runtime_error(QString("XML parse error: %1").arg(reader.errorString()).toStdString());
    }

    return result;
}
