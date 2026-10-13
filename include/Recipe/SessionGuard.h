/*
 * Copyright (c) 2026 Wolif
 * All rights reserved.
 */

/**
 * @file
 * @brief RAII guard that pins a recipe session across a unit execution.
 */
#ifndef __WOLIF_CENTER_CONTROL_RECIPE_SESSION_H__
#define __WOLIF_CENTER_CONTROL_RECIPE_SESSION_H__
namespace wolif{
namespace recipe{

class IVersionMaterial;
struct Transaction;
class SessionGuard {
public:
    explicit SessionGuard(IVersionMaterial* m);
    ~SessionGuard();

    SessionGuard(const SessionGuard&) = delete;
    SessionGuard& operator=(const SessionGuard&) = delete;

    Transaction* tx() {return tx_;}
    bool commit();
private:
    IVersionMaterial* m_;
    Transaction* tx_;
};

}
}

#endif