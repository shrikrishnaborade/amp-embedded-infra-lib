#include "infra/stream/OutputStream.hpp"
#include "infra/timer/test_helper/ClockFixture.hpp"
#include "infra/util/SharedOptional.hpp"
#include "lwip/init.h"
#include "lwip/lwip_cpp/ConnectionLwIp.hpp"
#include "services/network/test_doubles/ConnectionMock.hpp"
#include "gmock/gmock.h"

extern "C" uint32_t StaticLwIpRand()
{
    return 0;
}

extern "C" uint32_t HAL_GetTick()
{
    return 0;
}

class ConnectionLwIpTest
    : public testing::Test
    , public infra::ClockFixture
{
public:
    static void SetUpTestSuite()
    {
        lwip_init();
    }

    ConnectionLwIpTest()
    {
        pcb = tcp_new();
        really_assert(pcb != nullptr);
        pcb->state = ESTABLISHED;
        connection = connectionAllocator.Allocate(factory, pcb);
        auto observerPtr = observer.Emplace();
        connection->SetSelfOwnership(observerPtr);
        connection->Attach(observerPtr);
    }

    void FillSendPool()
    {
        EXPECT_CALL(*observer, SendStreamAvailable(testing::_))
            .Times(services::sendMemoryPoolSize - 1)
            .WillRepeatedly([](infra::SharedPtr<infra::StreamWriter>&& writer)
                {
                    infra::DataOutputStream::WithErrorPolicy stream{ *writer };
                    stream << uint8_t{ 42 };
                });

        for (std::size_t i = 0; i != services::sendMemoryPoolSize - 1; ++i)
        {
            connection->RequestSendStream(1);
            ExecuteAllActions();
        }

        otherPcb = tcp_new();
        really_assert(otherPcb != nullptr);
        otherPcb->state = ESTABLISHED;
        otherConnection = connectionAllocator.Allocate(factory, otherPcb);
        auto observerPtr = otherObserver.Emplace();
        otherConnection->SetSelfOwnership(observerPtr);
        otherConnection->Attach(observerPtr);
        EXPECT_CALL(*otherObserver, SendStreamAvailable(testing::_))
            .WillOnce([](infra::SharedPtr<infra::StreamWriter>&& writer)
                {
                    infra::DataOutputStream::WithErrorPolicy stream{ *writer };
                    stream << uint8_t{ 42 };
                });
        otherConnection->RequestSendStream(1);
        ExecuteAllActions();
    }

    services::ConnectionFactoryLwIp::WithFixedAllocator<1, 1, 1> factory;
    services::AllocatorConnectionLwIp::UsingAllocator<infra::SharedObjectAllocatorFixedSize>::WithStorage<2> connectionAllocator;
    infra::SharedOptional<testing::StrictMock<services::ConnectionObserverMock>> observer;
    infra::SharedOptional<testing::StrictMock<services::ConnectionObserverMock>> otherObserver;
    infra::SharedPtr<services::ConnectionLwIp> connection;
    infra::SharedPtr<services::ConnectionLwIp> otherConnection;
    tcp_pcb* pcb{};
    tcp_pcb* otherPcb{};
};

TEST_F(ConnectionLwIpTest, reset_while_waiting_for_send_memory_destroys_connection)
{
    FillSendPool();
    connection->RequestSendStream(1);
    connection = nullptr;

    pcb->errf(pcb->callback_arg, ERR_RST);

    pcb->state = CLOSED;
    tcp_abort(pcb);
    otherPcb->state = CLOSED;
    otherConnection->AbortAndDestroy();
    otherConnection = nullptr;
    EXPECT_THAT(connectionAllocator.NoneAllocated(), testing::IsTrue());
}

TEST_F(ConnectionLwIpTest, reset_releases_send_memory_for_another_waiting_connection)
{
    FillSendPool();
    otherConnection->RequestSendStream(1);
    connection = nullptr;

    EXPECT_CALL(*otherObserver, SendStreamAvailable(testing::_))
        .WillOnce([](infra::SharedPtr<infra::StreamWriter>&& writer)
            {
                infra::DataOutputStream::WithErrorPolicy stream{ *writer };
                stream << uint8_t{ 43 };
            });
    pcb->errf(pcb->callback_arg, ERR_RST);
    pcb->state = CLOSED;
    tcp_abort(pcb);
    ExecuteAllActions();

    otherPcb->state = CLOSED;
    otherConnection->AbortAndDestroy();
    otherConnection = nullptr;
    EXPECT_THAT(connectionAllocator.NoneAllocated(), testing::IsTrue());
}
