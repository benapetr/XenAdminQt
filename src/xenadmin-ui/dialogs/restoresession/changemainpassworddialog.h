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

#ifndef CHANGEMAINPASSWORDDIALOG_H
#define CHANGEMAINPASSWORDDIALOG_H

#include <QtWidgets/QDialog>
#include <QtCore/QByteArray>

namespace Ui
{
    class ChangeMainPasswordDialog;
}

/**
 * @brief Dialog for changing the main password.
 * 
 * Matches C# XenAdmin.Dialogs.RestoreSession.ChangeMainPasswordDialog
 */
class ChangeMainPasswordDialog : public QDialog
{
    Q_OBJECT

    public:
        explicit ChangeMainPasswordDialog(const QByteArray& currentPasswordHash, const QByteArray& currentSalt,
                                          const QByteArray& currentKeySalt, int kdfIterations, QWidget* parent = nullptr);
        ~ChangeMainPasswordDialog() override;

        QByteArray GetCurrentKey() const; //!< Of the password that is changed
        QByteArray GetDerivedKey() const;
        QByteArray GetKeySalt() const;
        QByteArray GetVerifyHash() const;
        QByteArray GetVerifySalt() const;
        int GetIterations() const;

    private slots:
        void okButton_Click();
        void currentTextBox_TextChanged();
        void mainTextBox_TextChanged();
        void reEnterMainTextBox_TextChanged();

    private:
        Ui::ChangeMainPasswordDialog* ui;
        QByteArray m_currentPasswordHash;
        QByteArray m_currentSalt;
        QByteArray m_currentKeySalt;
        QByteArray m_currentKey;
        int m_iterations;
        QByteArray m_derivedKey;
        QByteArray m_keySalt;
        QByteArray m_verifyHash;
        QByteArray m_verifySalt;
};

#endif // CHANGEMAINPASSWORDDIALOG_H
