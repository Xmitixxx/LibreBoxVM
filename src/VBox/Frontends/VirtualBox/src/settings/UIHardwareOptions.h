/* $Id$ */
/** @file
 * VBox Qt GUI - Machine settings and launch options.
 * SPDX-License-Identifier: GPL-3.0-only
 */
#pragma once

#include <QCoreApplication>
#include <QWidget>
#include "KFirmwareType.h"

class CMachine;
class QCheckBox;
class QComboBox;
class QLabel;
class QLineEdit;
class QPushButton;
class QDialog;

/** Values exchanged with the settings serialization thread. */
struct UISystemOverrides
{
    QString brand, vendorMode, bios, efi;
    KFirmwareType firmware = KFirmwareType_EFI;
    bool x86 = false;
    QString guestType;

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
    void setGuestType(const QString &strType);
    void enableEfi(bool enabled);
    QPushButton *leanButton() const { return m_pLean; }

private:
    void populateFirmware();
    void updateVendor();
    void updateBootHint();
    QLabel *m_pBootHint;
    QLabel *m_pVendor;
    QCheckBox *m_pLibreboot;
    QLineEdit *m_pBrand, *m_pBios, *m_pEfi;
    QComboBox *m_pVendorMode, *m_pFirmware;
    QPushButton *m_pLean;
    QWidget *m_pIdentity;
    bool m_fX86 = false;
    QString m_strGuestType;
    bool m_fWindows = false;
};

/** Shared translation context for the hardware controls on all VM settings pages. */
class UIHardwareOptions
{
    Q_DECLARE_TR_FUNCTIONS(UIHardwareOptions)

public:
    static QLineEdit *addGpuEditor(QWidget *pParent);
    static QString gpuName(CMachine &machine, bool &fLegacy);
    static int alignLabels(QWidget *pEditor, int iWidth);
    static QDialog *createSession(QWidget *pParent, CMachine machine, QWidget *pBoard, QWidget *pProcessor,
                                  QWidget *pScreen, QWidget *pStorage);
};
