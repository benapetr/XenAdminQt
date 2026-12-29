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

#include "sshcommand.h"
#include <QHostAddress>
#include <QUrl>

QString SshCommand::PickAddress(const QStringList& reported)
{
    QString first;
    for (const QString& text : reported)
    {
        QHostAddress address(text);
        if (address.isNull() || address == QHostAddress(QHostAddress::AnyIPv4) || address == QHostAddress(QHostAddress::AnyIPv6))
            continue;

        // The part after "%" can be any text. It names an interface of the guest, so it's of no use here anyway.
        address.setScopeId(QString());
        if (address.protocol() == QAbstractSocket::IPv4Protocol)
            return address.toString();
        if (first.isEmpty())
            first = address.toString();
    }
    return first;
}

QStringList SshCommand::TerminalArguments(const QString& terminal, const QString& target)
{
    if (terminal == "gnome-terminal" || terminal == "xfce4-terminal")
        return {"--", "ssh", target};

    // Separate arguments: xterm gives a single one to a shell
    if (terminal == "konsole" || terminal == "x-terminal-emulator" || terminal == "xterm")
        return {"-e", "ssh", target};
    return {};
}

QString SshCommand::Url(const QString& user, const QString& address)
{
    QUrl url;
    url.setScheme("ssh");
    url.setUserName(user, QUrl::DecodedMode);
    url.setHost(address); // Adds the brackets to an IPv6 address
    return url.toString(QUrl::FullyEncoded);
}
