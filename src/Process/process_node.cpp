#include <iostream>
/*
 * Copyright (c) 2026 Wolif
 * All rights reserved.
 */

# include "process_node.h"
using wolif::process::ProcessNode;
using wolif::process::NodeResult;
using wolif::process::NodeState;

int ProcessNode::do_execute(){
    state_ = NodeState::RUNNING;
    start_time_ = std::chrono::steady_clock::now();

    int pre_ret = pre_execute();
    if (pre_ret != 0) {
        state_ = NodeState::FAILED;
        last_error_ = "pre_execute failed: " + std::to_string(pre_ret);
        return pre_ret;
    }

    int exec_ret = execute();  // 子类实现具体逻辑

    int post_ret = post_execute();
    if (post_ret != 0) {
        state_ = NodeState::FAILED;
        last_error_ = "post_execute failed: " + std::to_string(post_ret);
        return post_ret;
    }

    end_time_ = std::chrono::steady_clock::now();

    if (exec_ret == 0) {
        state_ = NodeState::SUCCESS;
    } else {
        state_ = NodeState::FAILED;
        last_error_ = "execute failed: " + std::to_string(exec_ret);
    }

    return exec_ret;
}

void wolif::process::SpinNode::add_condition_node(std::shared_ptr<ConditionNode> cond_node)
{
    condition_nodes_.emplace_back(cond_node);
}

void wolif::process::SpinNode::add_execute_node(std::shared_ptr<ProcessNode> node)
{
    execute_nodes_.emplace_back(node);
}

int wolif::process::SpinNode::execute()
{
    if(condition_nodes_.empty() || execute_nodes_.empty()) return 0;
    int ret = 1;
    bool flag = true;
    constexpr int kMaxSpin = 10;  // offline stub: fast spin limit 
    int spin_count = 0;
    do{
        if (++spin_count >= kMaxSpin) {
            std::cout << "[DEBUG] " << __FILE__ << ":" << __LINE__ << " | spin_count=" << spin_count << " reached max" << std::endl;
            return -1;
        }
        for(const auto& execute_node : execute_nodes_){
            ret = execute_node->do_execute();
            std::cout << "[DEBUG] " << __FILE__ << ":" << __LINE__ << " | execute ret=" << ret << std::endl;
            if(ret != 0) return ret;
        }

        for(const auto& condition_node : condition_nodes_){
            ret = condition_node->do_execute();
            std::cout << "[DEBUG] " << __FILE__ << ":" << __LINE__ << " | condition ret=" << ret << std::endl;
            if (ret != 0) { flag = false; break; }
        }
        if(!flag) break;
    }while(1);
    return 0;
}

int wolif::process::ConditionNode::execute()
{
    return 0;
}
