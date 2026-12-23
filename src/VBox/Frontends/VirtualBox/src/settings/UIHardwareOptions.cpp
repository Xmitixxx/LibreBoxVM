/* $Id$ */
/** @file
 * VBox Qt GUI - Per-machine hardware overrides and external emulation.
 * @page pg_gui_hardware_options Hardware settings and QEMU sessions
 * SPDX-License-Identifier: GPL-3.0-only
 */
#include "UIHardwareOptions.h"
#include "UITranslationEventListener.h"
#include "UIGlobalSession.h"
#include "UIGuestOSType.h"
#include "CMachine.h"
#include "CFirmwareSettings.h"
#include "CMedium.h"
#include "CMediumAttachment.h"
#include "CPlatform.h"
#include "CPlatformX86.h"

#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QDialog>
#include <QDir>
#include <QDialogButtonBox>
#include <QFile>
#include <QListView>
#include <QSortFilterProxyModel>
#include <QStringListModel>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QProcess>
#include <QPushButton>
#include <QRegularExpression>
#include <QTextCursor>
#include <QTabBar>
#include <QToolButton>
#include <QPointer>
#include <VBox/vmm/cpumbrand.h>
#include <QVBoxLayout>

namespace
{
/** Only reconstruct a brand if all three override leaves are printable. */
static QString readBrand(CPlatformX86 cpu)
{
    QByteArray bytes;
    for (ULONG i = 0; i < 3; ++i)
    {
        ULONG aRegs[4] = {};
        cpu.GetCPUIDLeaf(0x80000002U + i, 0, aRegs[0], aRegs[1], aRegs[2], aRegs[3]);
        if (!cpu.isOk())
            return QString();
        for (ULONG uReg : aRegs)
            for (int j = 0; j < 4; ++j)
                bytes.append(char(uReg >> (8 * j)));
    }
    while (bytes.endsWith(char(0)))
        bytes.chop(1);
    for (char ch : bytes)
        if (ch < 32 || ch > 126)
            return QString();
    return QString::fromLatin1(bytes);
}

/** Update only UI text on a language change, keeping edits and selected IDs intact. */
template<typename Callback>
static void translateWith(QObject *pOwner, Callback callback)
{
    callback();
    QObject::connect(&translationEventListener(), &UITranslationEventListener::sigRetranslateUI, pOwner, callback);
}

static QLabel *fieldLabel(QWidget *pField, const char *pszName, const char *pszHint = nullptr)
{
    QLabel *pLabel = new QLabel;
    pLabel->setBuddy(pField);
    translateWith(pField, [pField, pLabel, pszName, pszHint]()
    {
        const QString name = UIHardwareOptions::tr(pszName);
        pLabel->setText(name);
        pField->setAccessibleName(name);
        if (pszHint)
            qobject_cast<QLineEdit *>(pField)->setPlaceholderText(UIHardwareOptions::tr(pszHint));
    });
    return pLabel;
}

static void translateItem(QComboBox *pCombo, int iIndex, const char *pszText)
{
    translateWith(pCombo, [pCombo, iIndex, pszText]()
    {
        const bool custom = pCombo->isEditable() && pCombo->currentText() != pCombo->itemText(pCombo->currentIndex());
        const QString text = pCombo->currentText();
        pCombo->setItemText(iIndex, UIHardwareOptions::tr(pszText));
        if (custom && pCombo->currentText() != text)
            pCombo->setEditText(text);
    });
}

static void addItem(QComboBox *pCombo, const char *pszText, const QString &value)
{
    pCombo->addItem(QString(), value);
    translateItem(pCombo, pCombo->count() - 1, pszText);
}

static QLineEdit *addField(QFormLayout *pForm, const char *strName, const char *strHint, bool fFile = false, QCheckBox *pPreset = 0)
{
    QLineEdit *pEdit = new QLineEdit;
    QLabel *pLabel = fieldLabel(pEdit, strName, strHint);
    pEdit->setClearButtonEnabled(true);
    if (!fFile)
        pForm->addRow(pLabel, pEdit);
    else
    {
        QHBoxLayout *pLine = new QHBoxLayout;
        pLine->addWidget(pEdit);
        QPushButton *pBrowse = new QPushButton;
        translateWith(pBrowse, [pBrowse]()
        {
            pBrowse->setText(UIHardwareOptions::tr("Browse…"));
        });
        if (pPreset)
        {
            pLine->insertWidget(0, pPreset);
            QObject::connect(pPreset, &QCheckBox::toggled, pEdit, &QWidget::setDisabled);
            QObject::connect(pPreset, &QCheckBox::toggled, pBrowse, &QWidget::setDisabled);
        }
        pLine->addWidget(pBrowse);
        QObject::connect(pBrowse, &QPushButton::clicked, pEdit, [pEdit, strName]()
        {
            const QString strPath = QFileDialog::getOpenFileName(pEdit, UIHardwareOptions::tr(strName), pEdit->text());
            if (!strPath.isEmpty())
                pEdit->setText(strPath);
        });
        pForm->addRow(pLabel, pLine);
    }
    return pEdit;
}

/** The catalogues are separate data files installed beside the manager. */
static QStringList readModels(const QString &strFile)
{
    QFile file(QCoreApplication::applicationDirPath() + "/" + strFile);
    QStringList models;
    if (file.open(QIODevice::ReadOnly | QIODevice::Text))
        while (!file.atEnd())
        {
            const QString line = QString::fromUtf8(file.readLine()).trimmed();
            if (!line.isEmpty() && !line.startsWith('#'))
                models << line;
        }
    return models;
}

/** Use the same manufacturer classification as the virtual CPU. */
static QString vendorFor(const QString &name, bool &fAdvanced)
{
    const char *psz = CPUMBrandVendor(name.toLatin1().constData(), &fAdvanced);
    return psz ? QString::fromLatin1(psz).trimmed() : QString();
}

/** Filter names without changing the editable field until accepted. */
static bool chooseModel(QLineEdit *pEdit, const QStringList &models, bool fGpu, bool fProfiles = false,
                        const QString &arch = QString())
{
    auto title = [&]()
    {
        if (fGpu)
            return UIHardwareOptions::tr("GPU profiles — Graphics card name");
        if (fProfiles)
            return UIHardwareOptions::tr("CPU profiles");
        return UIHardwareOptions::tr("QEMU models — %1").arg(arch);
    };
    if (models.isEmpty())
    {
        QMessageBox::warning(pEdit, title(), UIHardwareOptions::tr("Catalog unavailable. You can enter a value manually."));
        return false;
    }
    QDialog dialog(pEdit->window());
    dialog.resize(690, 480);
    QVBoxLayout layout(&dialog);
    QTabBar categories;
    QLabel warning;
    warning.setWordWrap(true);
    QStringList standard, advanced;
    if (fProfiles)
    {
        categories.addTab(QString());
        categories.addTab(QString());
        layout.addWidget(&categories);
        layout.addWidget(&warning);
        for (const QString &model : models)
        {
            bool fAdvanced;
            vendorFor(model, fAdvanced);
            (fAdvanced ? advanced : standard) << model;
        }
        categories.setCurrentIndex(advanced.contains(pEdit->text()) ? 1 : 0);
    }
    QLineEdit search;
    search.setClearButtonEnabled(true);
    layout.addWidget(&search);
    QLabel count;
    layout.addWidget(&count);
    QStringListModel source(models);
    QSortFilterProxyModel filter;
    filter.setSourceModel(&source);
    filter.setFilterCaseSensitivity(Qt::CaseInsensitive);
    QListView list;
    list.setModel(&filter);
    list.setEditTriggers(QAbstractItemView::NoEditTriggers);
    list.setUniformItemSizes(true);
    layout.addWidget(&list);
    QDialogButtonBox buttons(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
    layout.addWidget(&buttons);
    QPushButton *pOk = buttons.button(QDialogButtonBox::Ok);
    translateWith(&dialog, [&]()
    {
        dialog.setWindowTitle(title());
        if (fProfiles)
        {
            categories.setTabText(0, UIHardwareOptions::tr("Standard"));
            categories.setTabText(1, UIHardwareOptions::tr("Advanced"));
            warning.setText(UIHardwareOptions::tr("Advanced — An unusual vendor ID can cause a kernel panic. "
                                                  "Select Original to change only the CPU name."));
        }
        search.setPlaceholderText(fGpu ? UIHardwareOptions::tr("Search for a GPU…")
                                       : UIHardwareOptions::tr("Search for a processor…"));
        count.setText(UIHardwareOptions::tr("%1 of %2").arg(filter.rowCount()).arg(source.rowCount()));
        pOk->setText(UIHardwareOptions::tr("Select"));
    });
    pOk->setDefault(true);
    auto refresh = [&]()
    {
        filter.setFilterFixedString(search.text().trimmed());
        count.setText(UIHardwareOptions::tr("%1 of %2").arg(filter.rowCount()).arg(source.rowCount()));
        list.setCurrentIndex(filter.index(0, 0));
        pOk->setEnabled(filter.rowCount() > 0);
    };
    QObject::connect(&search, &QLineEdit::textChanged, &dialog, refresh);
    QObject::connect(&buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    QObject::connect(&buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    QObject::connect(&list, &QListView::activated, &dialog, &QDialog::accept);
    if (fProfiles)
    {
        auto switchCategory = [&](int iTab)
        {
            warning.setVisible(iTab == 1);
            source.setStringList(iTab == 1 ? advanced : standard);
            refresh();
        };
        QObject::connect(&categories, &QTabBar::currentChanged, &dialog, switchCategory);
        switchCategory(categories.currentIndex());
    }
    refresh();
    search.setFocus();
    if (dialog.exec() == QDialog::Accepted && list.currentIndex().isValid())
    {
        const QString strModel = list.currentIndex().data().toString();
        pEdit->setText(strModel);
        return true;
    }
    return false;
}

static QLineEdit *addModelField(QFormLayout *pForm, const char *strName, const char *strHint,
                                const char *strButton, QPushButton *&pButton)
{
    QLineEdit *pEdit = new QLineEdit;
    pEdit->setClearButtonEnabled(true);
    QLabel *pLabel = fieldLabel(pEdit, strName, strHint);
    QHBoxLayout *pRow = new QHBoxLayout;
    pRow->addWidget(pEdit);
    pButton = new QPushButton;
    translateWith(pButton, [pButton, strButton]() { pButton->setText(UIHardwareOptions::tr(strButton)); });
    pRow->addWidget(pButton);
    pForm->addRow(pLabel, pRow);
    return pEdit;
}

static QComboBox *addChoice(QFormLayout *pForm, const char *strName, const QStringList &items)
{
    QComboBox *pCombo = new QComboBox;
    QLabel *pLabel = fieldLabel(pCombo, strName);
    pCombo->addItems(items);
    pForm->addRow(pLabel, pCombo);
    return pCombo;
}


static QFormLayout *newForm(QWidget *pWidget)
{
    QFormLayout *pForm = new QFormLayout(pWidget);
    pForm->setContentsMargins(0, 0, 0, 0);
    pForm->setLabelAlignment(Qt::AlignRight | Qt::AlignVCenter);
    pForm->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
    return pForm;
}
}

bool UISystemOverrides::operator==(const UISystemOverrides &other) const
{
    return brand == other.brand && vendorMode == other.vendorMode && bios == other.bios
        && efi == other.efi && firmware == other.firmware && x86 == other.x86;
}

void UISystemOverrides::load(CMachine &machine)
{
    guestType = machine.GetOSTypeId();
    x86 = machine.GetPlatform().GetArchitecture() == KPlatformArchitecture_x86;
    if (x86)
    {
        brand = readBrand(machine.GetPlatform().GetX86());
        vendorMode = machine.GetExtraData("VBoxInternal/CPUM/BrandVendorMode");
        bios = machine.GetExtraData("VBoxInternal2/BiosRom");
    }
    efi = machine.GetExtraData("VBoxInternal2/EfiRom");
    firmware = machine.GetFirmwareSettings().GetFirmwareType();
    if (firmware == KFirmwareType_BIOS)
        firmware = KFirmwareType_EFI; /* Default variant when UEFI is first checked. */
}

bool UISystemOverrides::save(CMachine &machine, const UISystemOverrides &old) const
{
    if (x86 && brand != old.brand)
    {
        CPlatformX86 cpu = machine.GetPlatform().GetX86();
        const QByteArray bytes = brand.toLatin1();
        ULONG regs[12] = {};
        if (bytes.size() > 48 || cpu.isNull())
            return false;
        for (int i = 0; i < bytes.size(); ++i)
            regs[i / 4] |= ULONG(uchar(bytes[i])) << (8 * (i % 4));
        for (unsigned i = 0; i < 3; ++i)
        {
            if (bytes.isEmpty())
                cpu.RemoveCPUIDLeaf(0x80000002U + i, UINT32_MAX);
            else
                cpu.SetCPUIDLeaf(0x80000002U + i, UINT32_MAX, regs[4*i], regs[4*i+1], regs[4*i+2], regs[4*i+3]);
            if (!cpu.isOk())
                return false;
        }
    }
    if (x86 && vendorMode != old.vendorMode)
        machine.SetExtraData("VBoxInternal/CPUM/BrandVendorMode", vendorMode);
    if (machine.isOk() && x86 && bios != old.bios)
        machine.SetExtraData("VBoxInternal2/BiosRom", bios);
    if (machine.isOk() && efi != old.efi)
        machine.SetExtraData("VBoxInternal2/EfiRom", efi);
    return machine.isOk();
}

UIProcessorOptions::UIProcessorOptions(QWidget *pParent, QWidget *pBoard)
    : QWidget(pParent)
{
    QFormLayout *pBoot = newForm(pBoard);
    m_pFirmware = addChoice(pBoot, QT_TRANSLATE_NOOP("UIHardwareOptions", "UEFI version"), {});
    connect(&translationEventListener(), &UITranslationEventListener::sigRetranslateUI, this, [this]()
    {
        const int index = m_pFirmware->currentIndex();
        populateFirmware();
        m_pFirmware->setCurrentIndex(index);
    });
    m_pLibreboot = new QCheckBox("Libreboot");
    m_pBios = addField(pBoot, QT_TRANSLATE_NOOP("UIHardwareOptions", "BIOS ROM"),
                       QT_TRANSLATE_NOOP("UIHardwareOptions", "Built-in BIOS"), true, m_pLibreboot);
    m_pEfi = addField(pBoot, QT_TRANSLATE_NOOP("UIHardwareOptions", "EFI ROM"),
                      QT_TRANSLATE_NOOP("UIHardwareOptions", "Built-in EFI"), true);
    m_pBootHint = new QLabel;
    m_pBootHint->setWordWrap(true);
    pBoot->addRow(QString(), m_pBootHint);
    translateWith(m_pBootHint, [this]()
    {
        QString secureBoot = QCoreApplication::translate("UIMotherboardFeaturesEditor", "&Secure Boot");
        m_pBootHint->setText(QStringLiteral("⚠ Windows 11 → UEFI + TPM 2.0 + %1").arg(secureBoot.remove('&')));
    });
    connect(m_pLibreboot, &QCheckBox::toggled, this, &UIProcessorOptions::updateBootHint);
    updateBootHint();
    QVBoxLayout *pLayout = new QVBoxLayout(this);
    pLayout->setContentsMargins(0, 0, 0, 0);
    m_pIdentity = new QWidget;
    pLayout->addWidget(m_pIdentity);
    QFormLayout *pCpu = newForm(m_pIdentity);
    QPushButton *pChooseCpu;
    m_pBrand = addModelField(pCpu, QT_TRANSLATE_NOOP("UIHardwareOptions", "Processor name"),
                             QT_TRANSLATE_NOOP("UIHardwareOptions", "Default · Up to 48 ASCII characters"),
                             QT_TRANSLATE_NOOP("UIHardwareOptions", "CPU profiles…"), pChooseCpu);
    connect(pChooseCpu, &QPushButton::clicked, this, [this]()
    {
        if (chooseModel(m_pBrand, readModels("cpu-models.txt"), false, true)
            && !m_fWindows && m_pVendorMode->currentIndex() == 0)
        {
            bool fAdvanced;
            vendorFor(m_pBrand->text(), fAdvanced);
            if (fAdvanced)
                m_pVendorMode->setCurrentIndex(1);
        }
    });
    m_pBrand->setMaxLength(48);
    m_pVendorMode = addChoice(pCpu, QT_TRANSLATE_NOOP("UIHardwareOptions", "Vendor ID"), {});
    addItem(m_pVendorMode, QT_TRANSLATE_NOOP("UIHardwareOptions", "Automatic (dynamic for standard profiles)"), "");
    addItem(m_pVendorMode, QT_TRANSLATE_NOOP("UIHardwareOptions", "Dynamic"), "dynamic");
    addItem(m_pVendorMode, QT_TRANSLATE_NOOP("UIHardwareOptions", "Original (name only)"), "original");
    m_pVendor = new QLabel;
    m_pVendor->setWordWrap(true);
    pCpu->addRow(QString(), m_pVendor);
    connect(m_pBrand, &QLineEdit::textChanged, this, &UIProcessorOptions::updateVendor);
    connect(m_pVendorMode, &QComboBox::currentIndexChanged, this, &UIProcessorOptions::updateVendor);
    translateWith(this, [this]() { updateVendor(); });
    m_pLean = new QPushButton;
    translateWith(m_pLean, [this]()
    {
        m_pLean->setText(UIHardwareOptions::tr("Lightweight profile · 1 CPU, 512 MiB RAM, 16 MiB VRAM, 3D off"));
    });
    pLayout->addWidget(m_pLean, 0, Qt::AlignLeft);
}

void UIProcessorOptions::setGuestType(const QString &strType)
{
    m_strGuestType = strType;
    m_fWindows = gpGlobalSession->guestOSTypeManager().isWindows(strType);
    updateBootHint();
    updateVendor();
}

void UIProcessorOptions::updateVendor()
{
    bool fAdvanced;
    const QString vendor = vendorFor(m_pBrand->text(), fAdvanced);
    const int mode = m_pVendorMode->currentIndex();
    m_pVendorMode->setItemText(0, m_fWindows ? UIHardwareOptions::tr("Automatic")
                                             : UIHardwareOptions::tr("Automatic (dynamic for standard profiles)"));
    if (   vendor.isEmpty() || mode == 2 || (mode == 0 && (m_fWindows || fAdvanced))
        || (m_fWindows && CPUMWindowsBrandConflicts(vendor.toLatin1().constData(), fAdvanced)))
        m_pVendor->setText(!m_fWindows && mode == 0 && fAdvanced && !vendor.isEmpty()
            ? UIHardwareOptions::tr("Advanced · Original vendor retained. Select Dynamic to use %1.").arg(vendor)
            : UIHardwareOptions::tr("Original vendor retained."));
    else
        m_pVendor->setText(fAdvanced ? UIHardwareOptions::tr("Advanced · %1 · Risk of kernel panic.").arg(vendor)
                                   : UIHardwareOptions::tr("Standard · %1").arg(vendor));
}

void UIProcessorOptions::populateFirmware()
{
    m_pFirmware->clear();
    m_pFirmware->addItem(UIHardwareOptions::tr("Automatic"), KFirmwareType_EFI);
    if (m_fX86)
        m_pFirmware->addItem(UIHardwareOptions::tr("32-bit"), KFirmwareType_EFI32);
    m_pFirmware->addItem(UIHardwareOptions::tr("64-bit"), KFirmwareType_EFI64);
    if (m_fX86)
        m_pFirmware->addItem(UIHardwareOptions::tr("32-bit and 64-bit"), KFirmwareType_EFIDUAL);
}

void UIProcessorOptions::enableEfi(bool enabled)
{
    m_pFirmware->setEnabled(enabled);
    m_pLibreboot->setEnabled(!enabled);
    updateBootHint();
}

void UIProcessorOptions::updateBootHint()
{
    m_pBootHint->setVisible(m_strGuestType == "Windows11_64" && !m_pFirmware->isEnabled() && m_pLibreboot->isChecked());
}

void UIProcessorOptions::setValues(const UISystemOverrides &data)
{
    setGuestType(data.guestType);
    m_fX86 = data.x86;
    m_pIdentity->setVisible(data.x86);
    populateFirmware();
    m_pFirmware->setCurrentIndex(qMax(0, m_pFirmware->findData(data.firmware)));
    qobject_cast<QFormLayout *>(m_pBios->parentWidget()->layout())->setRowVisible(1, data.x86);
    m_pLibreboot->setChecked(data.bios == "Libreboot");
    m_pBios->setText(m_pLibreboot->isChecked() ? QString() : data.bios);
    m_pEfi->setText(data.efi);
    m_pBrand->setText(data.brand);
    m_pVendorMode->setCurrentIndex(qMax(0, m_pVendorMode->findData(data.vendorMode)));
}

UISystemOverrides UIProcessorOptions::values() const
{
    UISystemOverrides data;
    data.x86 = m_fX86;
    data.guestType = m_strGuestType;
    data.brand = m_pBrand->text();
    data.vendorMode = m_pVendorMode->currentData().toString();
    data.bios = m_pLibreboot->isChecked() ? QString("Libreboot") : m_pBios->text();
    data.efi = m_pEfi->text();
    data.firmware = KFirmwareType(m_pFirmware->currentData().toInt());
    return data;
}

bool UIProcessorOptions::confirmChanges(const UISystemOverrides &old) const
{
    const UISystemOverrides data = values();
    QStringList changes;
    if (data.bios != old.bios && data.bios != "Libreboot")
        changes << data.bios;
    if (data.efi != old.efi)
        changes << data.efi;
    for (const QString &path : changes)
        if (!path.isEmpty() && (!QDir::isAbsolutePath(path) || !QFileInfo(path).isFile()))
        {
            QMessageBox::warning(window(), UIHardwareOptions::tr("Firmware"), UIHardwareOptions::tr("Select an existing file using an absolute path. %1").arg(path));
            return false;
        }
    if (!QRegularExpression("^[ -~]{0,48}\\z").match(data.brand).hasMatch())
    {
        QMessageBox::warning(window(), UIHardwareOptions::tr("Processor"), UIHardwareOptions::tr("Use printable ASCII characters for the CPU name."));
        return false;
    }
    if (data.vendorMode == "dynamic" && (data.brand != old.brand || data.vendorMode != old.vendorMode))
    {
        bool fAdvanced;
        const QString vendor = vendorFor(data.brand, fAdvanced);
        if (!m_fWindows && fAdvanced && !vendor.isEmpty())
        {
            QMessageBox warning(QMessageBox::Warning, UIHardwareOptions::tr("Advanced CPU profile"),
                UIHardwareOptions::tr("Using vendor ID %1 may prevent the system from booting (kernel panic). "
                                      "To undo this change, power off the VM and select Original. Continue?").arg(vendor),
                QMessageBox::NoButton, window());
            warning.addButton(QMessageBox::No);
            warning.addButton(QMessageBox::Yes);
            warning.setDefaultButton(QMessageBox::No);
            warning.setEscapeButton(QMessageBox::No);
            QCheckBox *pOptIn = new QCheckBox(UIHardwareOptions::tr("Dynamic") + " (" + vendor + ")");
            warning.setCheckBox(pOptIn);
            warning.button(QMessageBox::Yes)->setEnabled(false);
            connect(pOptIn, &QCheckBox::toggled, warning.button(QMessageBox::Yes), &QWidget::setEnabled);
            return warning.exec() == QMessageBox::Yes && pOptIn->isChecked();
        }
    }
    return true;
}

int UIHardwareOptions::alignLabels(QWidget *pEditor, int iWidth)
{
    if (!pEditor)
        return iWidth;
    for (QFormLayout *pForm : pEditor->findChildren<QFormLayout *>())
        for (int i = 0; i < pForm->rowCount(); ++i)
            if (QLayoutItem *pItem = pForm->itemAt(i, QFormLayout::LabelRole))
                if (QWidget *pLabel = pItem->widget())
                {
                    iWidth = qMax(iWidth, pLabel->sizeHint().width());
                    pLabel->setMinimumWidth(iWidth);
                    if (QLabel *pText = qobject_cast<QLabel *>(pLabel))
                        pText->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
                }
    return iWidth;
}

QString UIHardwareOptions::gpuName(CMachine &machine, bool &fLegacy)
{
    const QString name = machine.GetExtraData("VBoxInternal2/GpuName");
    const QString id = machine.GetExtraData("VBoxInternal2/GpuPciId");
    if (name.isEmpty() && id.size() == 8)
        for (const QString &line : readModels("gpu-models.txt"))
            if (line.left(9).remove(':') == id)
            {
                fLegacy = true;
                return line.mid(10);
            }
    return name;
}

QLineEdit *UIHardwareOptions::addGpuEditor(QWidget *pParent)
{
    QPushButton *pChoose;
    QLineEdit *pGpu = addModelField(newForm(pParent),
                                    QT_TRANSLATE_NOOP("UIHardwareOptions", "Graphics card name"),
                                    QT_TRANSLATE_NOOP("UIHardwareOptions", "Default SMBIOS name"),
                                    QT_TRANSLATE_NOOP("UIHardwareOptions", "GPU profiles…"), pChoose);
    translateWith(pGpu, [pGpu]()
    {
        pGpu->setToolTip(UIHardwareOptions::tr("The SMBIOS name does not change the graphics controller or PCI IDs."));
    });
    QObject::connect(pChoose, &QPushButton::clicked, pGpu, [pGpu]()
    {
        QStringList models;
        for (const QString &line : readModels("gpu-models.txt"))
            models << line.mid(10);
        models.removeDuplicates();
        chooseModel(pGpu, models, true);
    });
    return pGpu;
}

namespace
{
/** Only the process console is modal. The four forms belong to the VM settings pages. */
class UIEmulationSession : public QDialog
{
public:
    UIEmulationSession(QWidget *pParent, CMachine machine, QWidget *pBoard, QWidget *pProcessor,
                       QWidget *pScreen, QWidget *pStorage)
        : QDialog(pParent), m_machine(machine), m_strId(machine.GetId().toString(QUuid::WithoutBraces))
    {
        translateWith(this, [this, name = machine.GetName()]()
        {
            setWindowTitle(UIHardwareOptions::tr("QEMU session — %1").arg(name));
        });
        resize(700, 330);
        QVBoxLayout *pLayout = new QVBoxLayout(this);
        prepareEmulation(section(pBoard, QT_TRANSLATE_NOOP("UIHardwareOptions", "Motherboard and boot")),
                         section(pProcessor, QT_TRANSLATE_NOOP("UIHardwareOptions", "Processor")),
                         section(pScreen, QT_TRANSLATE_NOOP("UIHardwareOptions", "Display")),
                         section(pStorage, QT_TRANSLATE_NOOP("UIHardwareOptions", "Disks and VirtIO")));
        QLabel *pInfo = new QLabel;
        translateWith(pInfo, [pInfo]()
        {
            pInfo->setText(UIHardwareOptions::tr("QEMU uses the memory size and processor count saved in the VM settings."));
        });
        pInfo->setWordWrap(true);
        pLayout->addWidget(pInfo);
        pLayout->addWidget(m_pNet);
        pLayout->addWidget(m_pSerial);
        m_pOutput = new QPlainTextEdit;
        m_pOutput->setReadOnly(true);
        m_pOutput->setMaximumBlockCount(1000);
        m_pOutput->setMinimumHeight(140);
        translateWith(m_pOutput, [this]()
        {
            m_pOutput->setPlaceholderText(UIHardwareOptions::tr("Check the command to preview QEMU settings from System, Display and Storage."));
        });
        pLayout->addWidget(m_pOutput);
        m_pInput = new QLineEdit;
        translateWith(m_pInput, [this]()
        {
            m_pInput->setPlaceholderText(UIHardwareOptions::tr("Serial command — Press Enter to send"));
        });
        m_pInput->hide();
        pLayout->addWidget(m_pInput);
        connect(m_pInput, &QLineEdit::returnPressed, this, [this]()
        {
            m_process.write(m_pInput->text().toUtf8() + '\r');
            m_pInput->clear();
        });

        QHBoxLayout *pButtons = new QHBoxLayout;
        pLayout->addLayout(pButtons);
        m_pPreview = new QPushButton;
        translateWith(m_pPreview, [this]()
        {
            m_pPreview->setText(UIHardwareOptions::tr("Check command"));
        });
        m_pClose = new QPushButton;
        translateWith(m_pClose, [this]()
        {
            m_pClose->setText(UIHardwareOptions::tr("Close"));
        });
        m_pRun = new QPushButton;
        pButtons->addWidget(m_pPreview);
        pButtons->addStretch();
        pButtons->addWidget(m_pClose);
        pButtons->addWidget(m_pRun);
        for (QPushButton *pButton : findChildren<QPushButton *>())
            pButton->setAutoDefault(false);
        connect(m_pClose, &QPushButton::clicked, this, &UIEmulationSession::reject);
        connect(m_pPreview, &QPushButton::clicked, this, [this]() { launch(true); });
        connect(m_pRun, &QPushButton::clicked, this, [this]()
        {
            if (m_process.state() == QProcess::NotRunning)
                launch(false);
            else if (QMessageBox::question(this, UIHardwareOptions::tr("Stop QEMU"),
                                           UIHardwareOptions::tr("Force the session to stop and discard temporary writes?"),
                                           QMessageBox::Yes | QMessageBox::No, QMessageBox::No) == QMessageBox::Yes)
                m_process.terminate();
        });
        m_process.setProcessChannelMode(QProcess::MergedChannels);
        connect(&m_process, &QProcess::readyReadStandardOutput, this, [this]()
        {
            m_pOutput->moveCursor(QTextCursor::End);
            m_pOutput->insertPlainText(QString::fromLocal8Bit(m_process.readAllStandardOutput()));
        });
        connect(&m_process, &QProcess::errorOccurred, this, [this](QProcess::ProcessError enmError)
        {
            if (enmError == QProcess::FailedToStart)
            {
                m_pOutput->appendPlainText(m_process.errorString());
                updateButtons();
            }
        });
        connect(&m_process, &QProcess::finished, this, [this](int iCode, QProcess::ExitStatus enmStatus)
        {
            if (iCode == 0 && enmStatus == QProcess::NormalExit)
            {
                m_pOutput->appendPlainText(m_fChecking ? UIHardwareOptions::tr("Command checked. No machine was started.") : UIHardwareOptions::tr("Session finished."));
            }
            else if (iCode == 143)
                m_pOutput->appendPlainText(UIHardwareOptions::tr("Session stopped."));
            else
                m_pOutput->appendPlainText(UIHardwareOptions::tr("Process exited with code %1.").arg(iCode));
            updateButtons();
        });
        translateWith(this, [this]() { updateButtons(); });
    }

    void reject() RT_OVERRIDE
    {
        if (m_process.state() == QProcess::NotRunning)
            QDialog::reject();
    }

    ~UIEmulationSession()
    {
        for (const QPointer<QWidget> &panel : m_panels)
            delete panel.data();
    }

private:
    QFormLayout *section(QWidget *pHost, const char *title)
    {
        QWidget *pPanel = new QWidget;
        m_panels << pPanel;
        pHost->layout()->addWidget(pPanel);
        QVBoxLayout *pLayout = new QVBoxLayout(pPanel);
        pLayout->setContentsMargins(0, 0, 0, 0);
        QToolButton *pToggle = new QToolButton;
        pToggle->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
        translateWith(pToggle, [pToggle, title]()
        {
            pToggle->setText(UIHardwareOptions::tr("QEMU · %1 (temporary session)").arg(UIHardwareOptions::tr(title)));
        });
        pToggle->setAutoRaise(true);
        pToggle->setCheckable(true);
        pToggle->setArrowType(Qt::RightArrow);
        pLayout->addWidget(pToggle, 0, Qt::AlignLeft);
        QWidget *pFields = new QWidget;
        pLayout->addWidget(pFields);
        pFields->hide();
        connect(pToggle, &QToolButton::toggled, pFields, [pToggle, pFields](bool open)
        {
            pToggle->setArrowType(open ? Qt::DownArrow : Qt::RightArrow);
            pFields->setVisible(open);
        });
        return newForm(pFields);
    }

    void prepareEmulation(QFormLayout *pBoard, QFormLayout *pProcessor, QFormLayout *pScreen, QFormLayout *pMedia)
    {
        m_pArch = addChoice(pBoard, QT_TRANSLATE_NOOP("UIHardwareOptions", "Architecture"),
                            {"x86_64", "i386", "aarch64", "arm", "riscv64", "riscv32"});
        m_pArch->setEditable(true);
        if (m_machine.GetPlatform().GetArchitecture() == KPlatformArchitecture_ARM)
            m_pArch->setCurrentText("aarch64");
        m_pAccel = addChoice(pProcessor, QT_TRANSLATE_NOOP("UIHardwareOptions", "Acceleration"), {});
        addItem(m_pAccel, QT_TRANSLATE_NOOP("UIHardwareOptions", "TCG (software emulation)"), "tcg");
#ifdef Q_OS_LINUX
        m_pAccel->addItem("KVM", "kvm");
#elif defined(Q_OS_MACOS)
        m_pAccel->addItem("Hypervisor.framework (HVF)", "hvf");
#elif defined(Q_OS_WIN)
        m_pAccel->addItem("Windows Hypervisor Platform (WHPX)", "whpx");
#endif
        m_pBoard = addField(pBoard, QT_TRANSLATE_NOOP("UIHardwareOptions", "Motherboard"),
                            QT_TRANSLATE_NOOP("UIHardwareOptions", "Automatic for PC, ARM and RISC-V"));
        QPushButton *pChoose;
        m_pCpu = addModelField(pProcessor, QT_TRANSLATE_NOOP("UIHardwareOptions", "Processor model"),
                               QT_TRANSLATE_NOOP("UIHardwareOptions", "Automatic"),
                               QT_TRANSLATE_NOOP("UIHardwareOptions", "QEMU models…"), pChoose);
        connect(m_pArch, &QComboBox::currentTextChanged, m_pCpu, &QLineEdit::clear);
        connect(pChoose, &QPushButton::clicked, this, [this]()
        {
            const QString arch = m_pArch->currentText().trimmed();
            if (!QRegularExpression("^[a-z0-9_][a-z0-9_-]*$").match(arch).hasMatch())
                return warn(UIHardwareOptions::tr("Invalid architecture."));
            QProcess query;
            query.setProcessChannelMode(QProcess::MergedChannels);
            query.start("qemu-system-" + arch, {"-cpu", "help"});
            if (!query.waitForFinished(3000) || query.exitCode() != 0)
                return warn(UIHardwareOptions::tr("Cannot read QEMU models for %1. Check the emulator installation.").arg(arch));
            QStringList models;
            const QRegularExpression pattern("^\\s+(?:x86\\s+)?([a-zA-Z0-9_.-]+)(?:\\s|$)");
            for (const QString &line : QString::fromLocal8Bit(query.readAllStandardOutput()).split('\n'))
            {
                if (line.startsWith("Recognized CPUID") || line.startsWith("Available CPU feature"))
                    break;
                const auto match = pattern.match(line);
                if (match.hasMatch())
                    models << match.captured(1);
            }
            models.removeDuplicates();
            if ((arch == "arm" || arch == "aarch64") && (m_pBoard->text().isEmpty() || m_pBoard->text() == "virt"))
            {
                /* -cpu help mixes 32/64-bit models and CPUs for unrelated boards. */
                const QStringList supported = arch == "arm"
                    ? QStringList{"cortex-a7", "cortex-a15", "max"}
                    : QStringList{"a64fx", "cortex-a35", "cortex-a53", "cortex-a55", "cortex-a57", "cortex-a72",
                                  "cortex-a76", "cortex-a710", "neoverse-n1", "neoverse-n2", "neoverse-v1", "max"};
                models.removeIf([&supported](const QString &model) { return !supported.contains(model); });
            }
            chooseModel(m_pCpu, models, false, false, arch);
        });
#ifdef Q_OS_LINUX
        m_pAffinity = addChoice(pProcessor, QT_TRANSLATE_NOOP("UIHardwareOptions", "Host CPU affinity"), {});
        addItem(m_pAffinity, QT_TRANSLATE_NOOP("UIHardwareOptions", "Automatic"), "");
        addItem(m_pAffinity, QT_TRANSLATE_NOOP("UIHardwareOptions", "Performance cores (P-cores)"), "performance");
        addItem(m_pAffinity, QT_TRANSLATE_NOOP("UIHardwareOptions", "Efficiency cores (E-cores)"), "efficiency");
        addItem(m_pAffinity, QT_TRANSLATE_NOOP("UIHardwareOptions", "Cores sharing the L3 cache"), "shared-l3");
        m_pAffinity->setEditable(true);
        translateWith(m_pAffinity, [this]()
        {
            m_pAffinity->setToolTip(UIHardwareOptions::tr("Enter a list of cores, for example 0-3,6."));
        });
#endif
        m_pRom = addField(pBoard, QT_TRANSLATE_NOOP("UIHardwareOptions", "QEMU firmware"),
                          QT_TRANSLATE_NOOP("UIHardwareOptions", "BIOS or EFI image for the selected board"), true);
        m_pKernel = addField(pBoard, QT_TRANSLATE_NOOP("UIHardwareOptions", "Kernel"),
                             QT_TRANSLATE_NOOP("UIHardwareOptions", "Optional"), true);
        m_pAppend = addField(pBoard, QT_TRANSLATE_NOOP("UIHardwareOptions", "Kernel parameters"),
                             QT_TRANSLATE_NOOP("UIHardwareOptions", "Optional"));
        m_pLean = new QCheckBox;
        translateWith(m_pLean, [this]()
        {
            m_pLean->setText(UIHardwareOptions::tr("Lightweight profile (1 CPU and 512 MiB)"));
        });
        m_pSerial = new QCheckBox;
        translateWith(m_pSerial, [this]()
        {
            m_pSerial->setText(UIHardwareOptions::tr("Interactive serial console"));
        });
        m_pHeadless = new QCheckBox;
        translateWith(m_pHeadless, [this]()
        {
            m_pHeadless->setText(UIHardwareOptions::tr("No graphical window"));
        });
        pProcessor->addRow(QString(), m_pLean);
        pScreen->addRow(QString(), m_pHeadless);

        QLabel *pNote = new QLabel;
        translateWith(pNote, [pNote]()
        {
            pNote->setText(UIHardwareOptions::tr("Changes are lost at shutdown. Allow enough space for a full copy of the virtual disk."));
        });
        pNote->setWordWrap(true);
        pMedia->addRow(pNote);
        m_pMedium = addChoice(pMedia, QT_TRANSLATE_NOOP("UIHardwareOptions", "VM disk"), {QString()});
        translateItem(m_pMedium, 0, QT_TRANSLATE_NOOP("UIHardwareOptions", "None or external image"));
        m_pMedium->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
        m_pMedium->setMinimumContentsLength(18);
        m_pDisk = addField(pMedia, QT_TRANSLATE_NOOP("UIHardwareOptions", "External image"),
                           QT_TRANSLATE_NOOP("UIHardwareOptions", "Optional, attached via VirtIO"), true);
        m_pFormat = addChoice(pMedia, QT_TRANSLATE_NOOP("UIHardwareOptions", "Image format"),
                              {QString(), "raw", "qcow2", "vdi", "vmdk", "vpc", "vhdx", "qed"});
        translateItem(m_pFormat, 0, QT_TRANSLATE_NOOP("UIHardwareOptions", "Automatic"));
        m_pIso = addField(pMedia, QT_TRANSLATE_NOOP("UIHardwareOptions", "ISO image"),
                          QT_TRANSLATE_NOOP("UIHardwareOptions", "VirtIO SCSI optical drive"), true);
        for (const CMediumAttachment &attachment : m_machine.GetMediumAttachments())
        {
            const CMedium medium = attachment.GetMedium();
            if (medium.isNull() || medium.GetHostDrive())
                continue;
            const QString strPath = medium.GetLocation();
            if (attachment.GetType() == KDeviceType_HardDisk)
                m_pMedium->addItem(strPath, medium.GetId().toString(QUuid::WithoutBraces));
            else if (attachment.GetType() == KDeviceType_DVD && m_pIso->text().isEmpty())
                m_pIso->setText(strPath);
        }
        const QString strAttachedIso = m_pIso->text();
        auto updateArch = [this, strAttachedIso](const QString &arch)
        {
            const bool arm = arch == "arm" || arch == "aarch64";
            if (arm)
            {
                m_pAccel->setCurrentIndex(0);
                if (m_machine.GetPlatform().GetArchitecture() == KPlatformArchitecture_x86 && m_pIso->text() == strAttachedIso)
                    m_pIso->clear();
            }
            m_pCpu->setPlaceholderText(arch == "arm" ? "cortex-a15" : arch == "aarch64" ? "max" : UIHardwareOptions::tr("Automatic"));
        };
        connect(m_pArch, &QComboBox::currentTextChanged, this, updateArch);
        updateArch(m_pArch->currentText());
        connect(&translationEventListener(), &UITranslationEventListener::sigRetranslateUI, this, [this]()
        {
            const QString arch = m_pArch->currentText();
            if (arch == "arm" || arch == "aarch64")
                m_pCpu->setPlaceholderText(arch == "arm" ? "cortex-a15" : "max");
        });
        m_pDisplay = addChoice(pScreen, QT_TRANSLATE_NOOP("UIHardwareOptions", "QEMU graphics card"), {});
        addItem(m_pDisplay, QT_TRANSLATE_NOOP("UIHardwareOptions", "Default"), "default");
        addItem(m_pDisplay, QT_TRANSLATE_NOOP("UIHardwareOptions", "None"), "none");
        m_pDisplay->addItem("VirtIO GPU", "virtio");
        m_pDisplay->addItem("VirtIO GPU 3D (VirGL)", "virtio-gl");
        m_pNet = new QCheckBox;
        translateWith(m_pNet, [this]()
        {
            m_pNet->setText(UIHardwareOptions::tr("User-mode VirtIO networking"));
        });

#ifdef Q_OS_LINUX
        m_pVfio = addField(pBoard, QT_TRANSLATE_NOOP("UIHardwareOptions", "PCI passthrough (VFIO)"),
                           QT_TRANSLATE_NOOP("UIHardwareOptions", "KVM only, e.g. 0000:01:00.0"));
        m_pVfio->setEnabled(false);
        connect(m_pAccel, &QComboBox::currentIndexChanged, this, [this]()
        {
            m_pVfio->setEnabled(m_pAccel->currentData().toString() == "kvm");
        });
#endif
    }

    void warn(const QString &strText)
    {
        QMessageBox::warning(isVisible() ? this : parentWidget(), windowTitle(), strText);
    }

    void launch(bool fCheck)
    {
        const QString arch = m_pArch->currentText().trimmed();
        if ((arch == "arm" || arch == "aarch64") && (m_pBoard->text().isEmpty() || m_pBoard->text() == "virt")
            && m_pKernel->text().isEmpty() && m_pRom->text().isEmpty())
            return warn(UIHardwareOptions::tr("Select a compatible ARM kernel or firmware to boot the system."));
        if (m_pMedium->currentIndex() > 0 && !m_pDisk->text().isEmpty())
            return warn(UIHardwareOptions::tr("Select either a VM disk or an external image."));
        QStringList args = {"--vm", m_strId, "--arch", m_pArch->currentText().trimmed(),
                            "--accel", m_pAccel->currentData().toString(), "--gpu", m_pDisplay->currentData().toString()};
        auto add = [&args](const QString &strFlag, const QString &strValue)
        {
            if (!strValue.isEmpty())
                args << strFlag + "=" + strValue;
        };
        add("--machine", m_pBoard->text());
        add("--cpu", m_pCpu->text());
        add("--firmware", m_pRom->text());
        add("--kernel", m_pKernel->text());
        add("--append", m_pAppend->text());
        add("--medium", m_pMedium->currentData().toString());
        add("--disk", m_pDisk->text());
        add("--iso", m_pIso->text());
        if (m_pFormat->currentIndex() > 0)
            add("--format", m_pFormat->currentText());
#ifdef Q_OS_LINUX
        const int iAffinity = m_pAffinity->findText(m_pAffinity->currentText());
        add("--affinity", iAffinity >= 0 ? m_pAffinity->itemData(iAffinity).toString() : m_pAffinity->currentText());
        if (m_pVfio->isEnabled() && !m_pVfio->text().isEmpty())
        {
            if (!fCheck && QMessageBox::warning(this, UIHardwareOptions::tr("Direct PCI device access"),
                 UIHardwareOptions::tr("This session can modify the physical device %1. Continue?").arg(m_pVfio->text()),
                 QMessageBox::Yes | QMessageBox::No, QMessageBox::No) != QMessageBox::Yes)
                return;
            add("--vfio", m_pVfio->text());
        }
#endif
        if (m_pLean->isChecked())
            args << "--lean";
        if (m_pNet->isChecked())
            args << "--virtio-net";
        if (m_pSerial->isChecked())
            args << "--serial";
        if (m_pHeadless->isChecked())
            args << "--headless";
        if (fCheck)
            args << "--dry-run";
        run(args, fCheck);
    }

    void run(const QStringList &args, bool fCheck)
    {
        if (m_machine.GetState() != KMachineState_PoweredOff)
            return warn(UIHardwareOptions::tr("Power off the virtual machine before continuing."));
        m_fChecking = fCheck;
        m_pOutput->clear();
        m_pOutput->show();
        if (!fCheck)
            m_pOutput->appendPlainText(UIHardwareOptions::tr("Starting QEMU…") + "\n");
        const QString strBin = QCoreApplication::applicationDirPath();
        QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
        env.insert("PATH", strBin + QDir::listSeparator() + env.value("PATH"));
        m_process.setProcessEnvironment(env);
        const QString strPath = strBin + "/VBoxEmulate.py";
#ifdef Q_OS_WIN
        m_process.start("python", QStringList{strPath} + args);
#else
        m_process.start(strPath, args);
#endif
        updateButtons();
    }

    void updateButtons()
    {
        const bool fBusy = m_process.state() != QProcess::NotRunning;
        const bool fRunning = fBusy && !m_fChecking;
        m_pClose->setEnabled(!fBusy);
        m_pNet->setEnabled(!fBusy);
        m_pSerial->setEnabled(!fBusy);
        m_pPreview->setEnabled(!fBusy);
        m_pRun->setEnabled(!fBusy || fRunning);
        m_pRun->setText(fRunning ? UIHardwareOptions::tr("Stop QEMU") : UIHardwareOptions::tr("Start QEMU"));
        m_pInput->setVisible(fRunning && m_pSerial->isChecked());
    }

    QList<QPointer<QWidget>> m_panels;
    CMachine m_machine;
    QString m_strId;
    QProcess m_process;
    bool m_fChecking = false;
    QPlainTextEdit *m_pOutput;
    QPushButton *m_pPreview, *m_pClose, *m_pRun;
    QComboBox *m_pArch, *m_pAccel, *m_pMedium, *m_pFormat, *m_pDisplay;
    QCheckBox *m_pLean, *m_pSerial, *m_pHeadless, *m_pNet;
    QLineEdit *m_pInput, *m_pBoard, *m_pCpu, *m_pRom, *m_pKernel, *m_pAppend, *m_pDisk, *m_pIso;
#ifdef Q_OS_LINUX
    QComboBox *m_pAffinity;
    QLineEdit *m_pVfio;
#endif
};
}

QDialog *UIHardwareOptions::createSession(QWidget *pParent, CMachine machine, QWidget *pBoard, QWidget *pProcessor,
                                         QWidget *pScreen, QWidget *pStorage)
{
    return new UIEmulationSession(pParent, machine, pBoard, pProcessor, pScreen, pStorage);
}
