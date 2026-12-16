/* $Id$ */
/** @file
 * VBox Qt GUI - Machine settings and launch options.
 * SPDX-License-Identifier: GPL-3.0-only
 */
#pragma once

#include <QWidget>
#include "KFirmwareType.h"

class CMachine;
class QComboBox;
class QLineEdit;
class QPushButton;
class QDialog;

/** Values exchanged with the settings serialization thread. */
struct UISystemOverrides
{
    QString brand, vendorMode, bios, efi;
    KFirmwareType firmware = KFirmwareType_EFI;
    bool x86 = false;

    bool operator==(const UISystemOverrides &other) const;
    void load(CMachine &machine);
    bool save(CMachine &machine, const UISystemOverrides &old) const;
};

class UIProcessorOptions : public QWidget
{
public:
    UIProcessorOptions(QWidget *pParent, QWidget *pBoard);
    void setValues(const UISystemOverrides &data);
    UISystemOverrides values() const;
    bool confirmChanges(const UISystemOverrides &old) const;
    void enableEfi(bool enabled);
    QPushButton *leanButton() const { return m_pLean; }

private:
    QLineEdit *m_pBrand, *m_pBios, *m_pEfi;
    QComboBox *m_pVendorMode, *m_pFirmware;
    QPushButton *m_pLean;
    QWidget *m_pIdentity;
    bool m_fX86 = false;
};

namespace UIHardwareOptions
{
    QLineEdit *addGpuEditor(QWidget *pParent);
    QString gpuName(CMachine &machine, bool &fLegacy);
    int alignLabels(QWidget *pEditor, int iWidth);
    QDialog *createSession(QWidget *pParent, CMachine machine, QWidget *pBoard, QWidget *pProcessor,
                           QWidget *pScreen, QWidget *pStorage);
}
