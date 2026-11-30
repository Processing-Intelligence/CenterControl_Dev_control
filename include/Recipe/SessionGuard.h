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
#include <utility>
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

/**
 * @brief Generic RAII session pinning a transaction of any versioned material
 *        that exposes Begin()/Commit()/Rollback() and whose transaction has a
 *        `work` member (RecipeManager / ProfileMaterial).
 *
 * 构造即开启会话（Begin），析构时若事务仍未提交（work 还在）则自动回滚；
 * commit() 成功后 work 被清空，析构不再回滚。与上方面向 IVersionMaterial 的
 * SessionGuard 并存：新数据链路（线扫轮廓物料）用本模板，刀库版控沿用原类。
 */
template<typename Material>
class SessionGuardT {
public:
    explicit SessionGuardT(Material* m)
        : m_(m), tx_(m ? m->Begin() : nullptr) {}
    ~SessionGuardT() {
        if (tx_) {
            if (tx_->work) m_->Rollback(tx_);   // 未提交 -> 回滚
            delete tx_;                          // 释放 Begin() 分配的事务
        }
    }

    SessionGuardT(const SessionGuardT&) = delete;
    SessionGuardT& operator=(const SessionGuardT&) = delete;

    decltype(std::declval<Material>().Begin()) tx() { return tx_; }
    bool commit() { return m_->Commit(tx_); }       // 成功提交后析构不再回滚
private:
    Material* m_;
    decltype(std::declval<Material>().Begin()) tx_;
};

}
}

#endif