/*
 * Copyright (c) 2026 Wolif
 * All rights reserved.
 */

#include "SessionGuard.h"
#include "IVersioned.h"
wolif::recipe::SessionGuard::SessionGuard(IVersionMaterial *m): m_(m), tx_(m->Begin())
{
}

wolif::recipe::SessionGuard::~SessionGuard()
{
    if(tx_->work)m_->Rollback(tx_);
}

bool wolif::recipe::SessionGuard::commit()
{
    return m_->Commit(tx_);
}
