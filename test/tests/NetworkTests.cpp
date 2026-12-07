/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#include <gtest/gtest.h>
#include <openrct2/Context.h>
#include <openrct2/OpenRCT2.h>
#include <openrct2/PlatformEnvironment.h>
#include <openrct2/config/Config.h>
#include <openrct2/core/File.h>
#include <openrct2/core/FileSystem.hpp>
#include <openrct2/core/Path.hpp>
#include <openrct2/network/NetworkBase.h>
#include <openrct2/network/NetworkConnection.h>
#include <openrct2/network/NetworkPacket.h>
#include <openrct2/network/Socket.h>

using namespace OpenRCT2;
using namespace OpenRCT2::Network;

class MockTcpSocket final : public ITcpSocket
{
public:
    SocketStatus GetStatus() const override
    {
        return _status;
    }
    const char* GetError() const override
    {
        return nullptr;
    }
    const char* GetHostName() const override
    {
        return "127.0.0.1";
    }
    std::string GetIpAddress() const override
    {
        return "127.0.0.1";
    }

    void Listen(uint16_t) override
    {
        _status = SocketStatus::listening;
    }
    void Listen(const std::string&, uint16_t) override
    {
        _status = SocketStatus::listening;
    }
    std::unique_ptr<ITcpSocket> Accept() override
    {
        return nullptr;
    }

    void Connect(const std::string&, uint16_t) override
    {
        _status = SocketStatus::connected;
    }
    void ConnectAsync(const std::string&, uint16_t) override
    {
        _status = SocketStatus::connecting;
    }

    void SetInboundData(const std::vector<uint8_t>& data)
    {
        _inboundData = data;
        _inboundOffset = 0;
    }

    size_t SendData(const void*, size_t size) override
    {
        return size;
    }
    ReadPacket ReceiveData(void* buffer, size_t size, size_t* sizeReceived) override
    {
        if (_inboundOffset >= _inboundData.size())
        {
            *sizeReceived = 0;
            return ReadPacket::noData;
        }
        size_t available = _inboundData.size() - _inboundOffset;
        size_t toCopy = std::min(size, available);
        std::memcpy(buffer, _inboundData.data() + _inboundOffset, toCopy);
        _inboundOffset += toCopy;
        *sizeReceived = toCopy;
        return ReadPacket::success;
    }

    void SetNoDelay(bool) override
    {
    }

    void Finish() override
    {
    }
    void Disconnect() override
    {
        _status = SocketStatus::closed;
    }
    void Close() override
    {
        _status = SocketStatus::closed;
    }

private:
    SocketStatus _status = SocketStatus::connected;
    std::vector<uint8_t> _inboundData;
    size_t _inboundOffset = 0;
};

class NetworkTests : public testing::Test
{
protected:
    void SetUp() override
    {
        gOpenRCT2Headless = true;
        gOpenRCT2NoGraphics = true;
        _context = CreateContext();
        try
        {
            _context->Initialise();
        }
        catch (...)
        {
        }
    }

    std::unique_ptr<IContext> _context;
};

TEST_F(NetworkTests, MapRequestWithoutPlayerDisconnectsAndDoesNotCrash)
{
    NetworkBase network(*_context);

    Connection connection;
    auto mockSocket = std::make_unique<MockTcpSocket>();
    connection.socket = std::move(mockSocket);
    connection.authStatus = Auth::none;
    connection.player = nullptr;

    Packet packet(Command::mapRequest);
    packet << static_cast<uint32_t>(0); // 0 objects

    // Before the fix, this would crash because it accesses connection.player->Name
    // After the fix, it should detect connection.player == nullptr and disconnect.
    network.ServerHandleMapRequest(connection, packet);

    EXPECT_TRUE(connection.shouldDisconnect);
}

class NetworkGroupsTests : public NetworkTests
{
protected:
    void SetUp() override
    {
        Path::CreateDirectory(_userDir);
        auto groupsJson = std::string_view(R"({ "default_group": 0, "groups": [] })");
        File::WriteAllBytes(Path::Combine(_userDir, u8"groups.json"), groupsJson.data(), groupsJson.size());

        gCustomUserDataPath = _userDir;
        NetworkTests::SetUp();
    }

    void TearDown() override
    {
        _context.reset();
        gCustomUserDataPath = {};
        Path::DeleteDirectory(_userDir);
    }

    u8string _userDir = u8"test-empty-groups";
};

TEST_F(NetworkGroupsTests, LoadGroupsWithEmptyGroupsArraySetsUpDefaultGroups)
{
    NetworkBase network(*_context);

    // Before the fix, this aborted with std::out_of_range as there was no host group.
    network.LoadGroups();

    EXPECT_EQ(network.group_list.size(), 3u);
}

class NetworkServerLogTests : public NetworkTests
{
protected:
    void SetUp() override
    {
        Path::CreateDirectory(_userDir);
        gCustomUserDataPath = _userDir;
        NetworkTests::SetUp();
        Config::Get().network.logServerActions = true;
    }

    void TearDown() override
    {
        Config::Get().network.logServerActions = false;
        _context.reset();
        gCustomUserDataPath = {};
        Path::DeleteDirectory(_userDir);
    }

    u8string _userDir = u8"test-server-logs";
};

// Issue #10338: BeginServerLog() used to pass the in-game server name as a
// subdirectory of the serverlogs directory. Server names may contain
// characters that are invalid in directory names (e.g. '?' on Windows),
// which made directory creation fail silently, the log file was never
// opened and log_server_actions = true produced no output at all. Server
// logs are now written directly into serverlogs/ without a server-name
// subdirectory (the same layout chat logs use).
TEST_F(NetworkServerLogTests, BeginLogCreatesServerLogsDirectoryWithoutServerNameSubdirectory)
{
    NetworkBase network(*_context);
    auto directory = _context->GetPlatformEnvironment().GetDirectoryPath(DirBase::user, DirId::serverLogs);

    // The in-game server name can contain characters that are invalid in
    // directory names; BeginServerLog() no longer uses it in the log path.
    network.ServerName = "Free For All [New? Join us here]";

    // Mirrors the call made by NetworkBase::BeginServerLog().
    auto path = network.BeginLog(directory, "", "%Y%m%d-%H%M%S.txt");

    // The serverlogs directory must have been created so that
    // BeginServerLog() can open the log file in it.
    EXPECT_TRUE(Path::DirectoryExists(directory));

    // The log file sits directly inside serverlogs/, not in a ServerName
    // subdirectory.
    EXPECT_EQ(Path::GetDirectory(path), directory);
    EXPECT_EQ(Path::GetFileName(path).find("Free For All"), std::string::npos);

    // Filename matches the %Y%m%d-%H%M%S.txt pattern.
    auto fileName = Path::GetFileName(path);
    ASSERT_EQ(fileName.size(), 19u);
    EXPECT_EQ(fileName[8], '-');
    EXPECT_EQ(fileName.substr(15, 4), ".txt");
}

// With log_server_actions = true the log file created by BeginServerLog()
// must be openable and AppendLog() must produce timestamped lines.
TEST_F(NetworkServerLogTests, AppendLogWritesTimestampedLineWhenLogServerActionsEnabled)
{
    ASSERT_TRUE(Config::Get().network.logServerActions);

    NetworkBase network(*_context);
    auto directory = _context->GetPlatformEnvironment().GetDirectoryPath(DirBase::user, DirId::serverLogs);
    auto path = network.BeginLog(directory, "", "%Y%m%d-%H%M%S.txt");

    // Mirrors how BeginServerLog() opens the log file.
    std::ofstream fs;
    fs.open(fs::u8path(path), std::ios::out | std::ios::app | std::ios::binary);
    ASSERT_TRUE(fs.is_open());
    network.AppendLog(fs, "Server started");
    fs.close();

    auto content = File::ReadAllText(path);
    // Lines are prefixed with a timestamp, e.g. "[2026/01/01 12:00:00] ".
    EXPECT_NE(content.find('['), std::string::npos);
    EXPECT_NE(content.find("Server started"), std::string::npos);
}

TEST(SocketTests, ConnectToClosedPortThrows)
{
    // Nothing listens on port 1 on loopback, so the connection is refused.
    auto socket = CreateTcpSocket();
    EXPECT_ANY_THROW(socket->Connect("127.0.0.1", 1));
    EXPECT_NE(socket->GetStatus(), SocketStatus::connected);
}
