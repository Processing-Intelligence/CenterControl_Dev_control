/*
 * Copyright (c) 2026 Wolif
 * All rights reserved.
 */

#include <gtest/gtest.h>
#include "device.h"
#include <vector>
#include <string>
#include <algorithm>
#include <memory>

using namespace wolif::device_abstraction;

class TestDeviceRegister: public ::testing::Test {
protected:
    void SetUp() override{
        device_ = std::make_unique<PLCDevice >();
        call_order_.clear();
    }

    void TearDown() override{
        device_->Close();
    }

    void SetupReadCallbacks(){
        device_->SetBeforeReadCb([this](){
            call_order_.push_back("before_read");
        });
        device_->SetReadCb([this](){
            call_order_.push_back("read");
            return true;
        });
        device_->SetAfterReadCb([this](){
            call_order_.push_back("after_read");
        });
    }

    void SetupWriteCallbacks(){
        device_->SetBeforeWriteCb([this](){
            call_order_.push_back("before_write");
        });
        device_->SetWriteCb([this](){
            call_order_.push_back("write");
            return true;
        });
        device_->SetAfterWriteCb([this](){
            call_order_.push_back("after_write");   
        });
    }

    std::unique_ptr<PLCDevice > device_;
    std::vector<std::string > call_order_;
};

TEST_F(TestDeviceRegister, TableHasNoDuplicateIds){
    const auto& points = device_->DataPoints();
    std::vector<std::string > ids;
    for(const auto& p: points){
        ids.push_back(p.id);
    }
    std::sort(ids.begin(), ids.end());
    auto it = std::adjacent_find(ids.begin(), ids.end());
    EXPECT_EQ(it, ids.end()) << "has duplicate id";
}

TEST_F(TestDeviceRegister, ReadPointsAreOnDB1) {
    const auto& points = device_->DataPoints();
    for (const auto& p : points) {
        if (p.access == Access::READ || p.access == Access::RW) {
            EXPECT_EQ(p.db, 1) << "read point " << p.id << " is not existed in DB1";
        }
    }
}

TEST_F(TestDeviceRegister, WritePointsAreOnDB2) {
    const auto& points = device_->DataPoints();
    for (const auto& p : points) {
        if (p.access == Access::WRITE || p.access == Access::RW) {
            EXPECT_EQ(p.db, 2) << "write point " << p.id << " is not existed in DB2";
        }
    }
}

TEST_F(TestDeviceRegister, SameDBPointsDoNotOverlap) {
    const auto& points = device_->DataPoints();
  
    for (int db = 1; db <= 2; db++) {
        std::vector<const DataPoint*> db_points;
        for (const auto& p : points) {
            if (p.db == db) db_points.push_back(&p);
        }
        
        std::sort(db_points.begin(), db_points.end(),
            [](const DataPoint* a, const DataPoint* b) { return a->start < b->start; });
       
        for (size_t i = 1; i < db_points.size(); i++) {
            EXPECT_GE(db_points[i]->start, db_points[i-1]->start + db_points[i-1]->size)
                << "DB" << db << " addr overlap: " << db_points[i-1]->id
                << " (start=" << db_points[i-1]->start << ", size=" << db_points[i-1]->size
                << ") 与 " << db_points[i]->id
                << " (start=" << db_points[i]->start << ")";
        }
    }
}

TEST_F(TestDeviceRegister, OpenReturnsTrue){
    EXPECT_TRUE(device_->Open());
}

TEST_F(TestDeviceRegister, CloseDoesNotCrash){
    device_->Open();
    EXPECT_NO_THROW(device_->Close());
}

TEST_F(TestDeviceRegister, OpenWithParamsWorks){
    EXPECT_TRUE(device_->Open("192.168.1.100", 0, 1));
}

TEST_F(TestDeviceRegister, ReadExistingReadPointSucceeds){
    SetupReadCallbacks();
    uint8_t value = 0;
    EXPECT_TRUE(device_->Read("Function_state", &value, 1));
}

TEST_F(TestDeviceRegister, ReadWritePointFails){
    SetupReadCallbacks();
    uint8_t value = 0;
    EXPECT_FALSE(device_->Read("Function", &value, 1));
}

TEST_F(TestDeviceRegister, ReadNonExistentIdFails){
    SetupReadCallbacks();
    uint8_t value = 0;
    EXPECT_FALSE(device_->Read("NonExistent", &value, 1));
}

TEST_F(TestDeviceRegister, ReadWithWrongSizeFails) {
    SetupReadCallbacks();
    uint16_t value = 0;
    EXPECT_FALSE(device_->Read("Function_state", &value, 2));
}

TEST_F(TestDeviceRegister, ReadCallbackOrderIsCorrect){
     SetupReadCallbacks();
    uint8_t value = 0;
    device_->Read("Function_state", &value, 1);
    ASSERT_EQ(call_order_.size(), 3);
    EXPECT_EQ(call_order_[0], "before_read");
    EXPECT_EQ(call_order_[1], "read");
    EXPECT_EQ(call_order_[2], "after_read");
}

TEST_F(TestDeviceRegister, ReadFailsWhenReadCallbackReturnsFalse) {
    device_->SetBeforeReadCb([](){});
    device_->SetReadCb([]() -> bool { return false; }); // 失败
    device_->SetAfterReadCb([](){});
    uint8_t value = 0;
    EXPECT_FALSE(device_->Read("Function_state", &value, 1));
}

TEST_F(TestDeviceRegister, WriteExistingWritePointSucceeds) {
    SetupWriteCallbacks();
    uint8_t value = 2;
    EXPECT_TRUE(device_->Write("Function", &value, 1));
}

TEST_F(TestDeviceRegister, WriteReadPointFails) {
    SetupWriteCallbacks();
    uint8_t value = 2;
    // Function_state 是读点，写应该失败
    EXPECT_FALSE(device_->Write("Function_state", &value, 1));
}

TEST_F(TestDeviceRegister, WriteNonExistentIdFails) {
    SetupWriteCallbacks();
    uint8_t value = 2;
    EXPECT_FALSE(device_->Write("NonExistent", &value, 1));
}

TEST_F(TestDeviceRegister, WriteWithWrongSizeFails) {
    SetupWriteCallbacks();
    uint16_t value = 2;
    // Function 是 U8 (1字节)，传 size=2 应该失败
    EXPECT_FALSE(device_->Write("Function", &value, 2));
}

TEST_F(TestDeviceRegister, WriteWithoutCallbacksFails) {
    uint8_t value = 2;
    // 没设置任何回调，应该失败
    EXPECT_FALSE(device_->Write("Function", &value, 1));
}

TEST_F(TestDeviceRegister, WriteCallbackOrderIsCorrect) {
    SetupWriteCallbacks();
    uint8_t value = 2;
    device_->Write("Function", &value, 1);
    ASSERT_EQ(call_order_.size(), 3);
    EXPECT_EQ(call_order_[0], "before_write");
    EXPECT_EQ(call_order_[1], "write");
    EXPECT_EQ(call_order_[2], "after_write");
}

TEST_F(TestDeviceRegister, WriteFailsWhenWriteCallbackReturnsFalse) {
    device_->SetBeforeWriteCb([](){});
    device_->SetWriteCb([]() -> bool { return false; }); // 失败
    device_->SetAfterWriteCb([](){});
    uint8_t value = 2;
    EXPECT_FALSE(device_->Write("Function", &value, 1));
}

// TEST_F(TestDeviceRegister, ReadWithNullOutPointerFails) {
//     SetupReadCallbacks();
//     EXPECT_FALSE(device_->Read("Function_state", nullptr, 1));
// }

// TEST_F(TestDeviceRegister, WriteWithNullValuePointerFails) {
//     SetupWriteCallbacks();
//     EXPECT_FALSE(device_->Write("Function", nullptr, 1));
// }

TEST_F(TestDeviceRegister, ReadWithZeroSizeFails) {
    SetupReadCallbacks();
    uint8_t value = 0;
    EXPECT_FALSE(device_->Read("Function_state", &value, 0));
}

TEST_F(TestDeviceRegister, WriteWithZeroSizeFails) {
    SetupWriteCallbacks();
    uint8_t value = 2;
    EXPECT_FALSE(device_->Write("Function", &value, 0));
}

TEST_F(TestDeviceRegister, FunctionStatePointIsCorrect) {
    const auto& points = device_->DataPoints();
    auto it = std::find_if(points.begin(), points.end(),
        [](const DataPoint& p) { return p.id == "Function_state"; });
    ASSERT_NE(it, points.end());
    EXPECT_EQ(it->db, 1);
    EXPECT_EQ(it->start, 0);
    EXPECT_EQ(it->size, 1);
    EXPECT_EQ(it->type, DataType::U8);
    EXPECT_EQ(it->access, Access::READ);
}

TEST_F(TestDeviceRegister, FunctionPointIsCorrect) {
    const auto& points = device_->DataPoints();
    auto it = std::find_if(points.begin(), points.end(),
        [](const DataPoint& p) { return p.id == "Function"; });
    ASSERT_NE(it, points.end());
    EXPECT_EQ(it->db, 2);
    EXPECT_EQ(it->start, 0);
    EXPECT_EQ(it->size, 1);
    EXPECT_EQ(it->type, DataType::U8);
    EXPECT_EQ(it->access, Access::WRITE);
}

TEST_F(TestDeviceRegister, RotaryTposPointIsCorrect) {
    const auto& points = device_->DataPoints();
    auto it = std::find_if(points.begin(), points.end(),
        [](const DataPoint& p) { return p.id == "Rotary_tpos"; });
    ASSERT_NE(it, points.end());
    EXPECT_EQ(it->db, 2);
    EXPECT_EQ(it->start, 2);
    EXPECT_EQ(it->size, 4);
    EXPECT_EQ(it->type, DataType::I32);
    EXPECT_EQ(it->access, Access::WRITE);
}
