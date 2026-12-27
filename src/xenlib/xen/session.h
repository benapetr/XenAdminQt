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

#ifndef XEN_SESSION_H
#define XEN_SESSION_H

#include "../xenlib_global.h"
#include "apiversion.h"
#include <QtCore/QObject>
#include <QtCore/QString>
#include <QtCore/QStringList>

class XenConnection;

namespace XenAPI
{
    class XENLIB_EXPORT Session : public QObject
    {
        Q_OBJECT
        public:
            explicit Session(XenConnection* connection, QObject* parent = nullptr);
            ~Session();

            bool Login(const QString& username, const QString& password);
            void Logout();
            void LogoutWithoutDisconnect();
            bool IsLoggedIn() const;

            // Session duplication for separate TCP streams. The duplicate owns the connection it
            // runs on: deleting the session closes it. Delete it on the thread that created it.
            static Session* DuplicateSession(Session* originalSession, QObject* parent = nullptr);

            //! Use a login that another session made, instead of our own. With ownsToken, this session
            //! logs it out in the end.
            void AdoptLogin(const QString& sessionId, const QString& username, const QString& password, bool ownsToken);

            QString GetSessionID() const;
            QString GetUsername() const;
            QString GetPassword() const;
            QString GetLastError() const;
            QStringList GetLastErrorDescription() const;
            XenConnection* GetConnection() const;
            bool IsLocalSuperuser() const;
            QString GetSessionSubject() const;
            QString GetUserSid() const;
            QStringList GetPermissions() const;
            //! Who is logged in, for messages: "Local root account", or the display or login name of a
            //! directory user (C# Session.UserFriendlyName)
            QString UserFriendlyName() const;

            // API version management
            APIVersion GetAPIVersion() const;
            void SetAPIVersion(APIVersion version);
            bool ApiVersionMeets(APIVersion required) const;

            // API communication - this is always synchronous, despite it's also using the worker thread, it waits for it to finish
            QByteArray SendApiRequest(const QString& jsonRequest);

            //! C# Session.STANDARD_TIMEOUT: some calls take long, and giving up doesn't stop the server
            static constexpr int STANDARD_TIMEOUT_MS = 24 * 60 * 60 * 1000;
            static constexpr int SHORT_TIMEOUT_MS = 60 * 1000;
            /**
             * How long SendApiRequest waits for the answer, STANDARD_TIMEOUT_MS by default. On the
             * GUI thread never longer than SHORT_TIMEOUT_MS. A lost connection is noticed earlier.
             */
            void SetRequestTimeout(int timeoutMs);

            bool GetOwnsSessionToken() const;
            void SetOwnsSessionToken(bool ownsToken);
            void DetachConnection();

        signals:
            void loginSuccessful();
            void loginFailed(const QString& reason);
            void loggedOut();
            void needsRedirectToMaster(const QString& masterAddress);

        private:
            bool parseLoginResponse(const QByteArray& response);
            QString extractAuthenticationError(const QByteArray& response);
            QString buildLoginRequest(const QString& username, const QString& password);
            QString buildLogoutRequest();
            void SetupSessionDetails();
            void SetAPIVersion();
            void SetADDetails();
            void SetRbacPermissions();

            class Private;
            Private* d;
    };
}

#endif // XEN_SESSION_H
