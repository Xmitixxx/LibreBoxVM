/* $Id$ */
/** @file
 * VBox Qt GUI - Machine settings and launch options.
 * SPDX-License-Identifier: GPL-3.0-only
 */
#pragma once

#include "UILibraryDefs.h"
class QWidget;
class QUuid;

/** Entry point shared by the VM manager and the settings window. */
class SHARED_LIBRARY_STUFF UIHardwareOptions
{
public:
    /** Edit the selected local machine without retaining a machine lock. */
    static void showFor(QWidget *pParent, const QUuid &uMachineId, int iTab = 0);
};
