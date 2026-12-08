#include "Bank.h"

#include "GameGlobals.h"

namespace
{
    // BANK fields.
    constexpr int kMasterBalance = 0x0B;
    constexpr int kBalance = 0x0F;
    constexpr int kTransactionFlag = 0x13;
    // BANK-TRANS fields.
    constexpr int kAmount = 0x0B;
    constexpr int kDate = 0x0F;
    // TRANSACT keeps this many transactions.
    constexpr int kKept = 9;

    uint8_t* BankBytes()
    {
        const int bank = FindInstanceOfClass("BANK");
        return bank ? g_world.data.MutableInstanceBytes(bank) : nullptr;
    }
}

namespace Bank
{
    int64_t Balance()
    {
        const uint8_t* bank = BankBytes();
        return bank ? ReadDouble(bank + kBalance) : 0;
    }

    int64_t BookedBalance()
    {
        const uint8_t* bank = BankBytes();
        return bank ? ReadDouble(bank + kMasterBalance) : 0;
    }

    void SetBalance(int64_t value)
    {
        if (uint8_t* bank = BankBytes())
            WriteDouble(bank + kBalance, value);
    }

    bool CanAfford(int64_t amount)
    {
        return !(amount > Balance());
    }

    void InitBalance()
    {
        if (uint8_t* bank = BankBytes())
            WriteDouble(bank + kBalance, ReadDouble(bank + kMasterBalance));
    }

    void Add(int64_t amount)
    {
        SetBalance(Balance() + amount);
        if (uint8_t* bank = BankBytes())
            bank[kTransactionFlag] = 1;
    }

    void Transact(int kind)
    {
        Starflight::DataArchive& data = g_world.data;
        const int bankOffset = FindInstanceOfClass("BANK");
        uint8_t* bank = BankBytes();
        if (!bank || bank[kTransactionFlag] == 0)
            return;

        const int transaction = data.CreateInstance(ClassIdByName("BANK-TRANS"), kind);
        if (transaction == 0)
            return;
        data.AppendChild(bankOffset, transaction);
        std::vector<int> all = ChildOffsets(bankOffset);
        if (static_cast<int>(all.size()) > kKept)
            data.DeleteInstance(all.front());

        bank = BankBytes();
        uint8_t* entry = data.MutableInstanceBytes(transaction);
        WriteDouble(entry + kAmount, ReadDouble(bank + kMasterBalance) - ReadDouble(bank + kBalance));
        WriteWord(entry + kDate, static_cast<int>(GameVariable("STARDATE")));
        WriteDouble(bank + kMasterBalance, ReadDouble(bank + kBalance));
        bank[kTransactionFlag] = 0;
    }

    void Charge(int64_t amount, int kind)
    {
        InitBalance();
        Add(amount);
        Transact(kind);
    }

    void Interest()
    {
        InitBalance();
        const int64_t days = GameVariable("STARDATE") - GameVariable("PORTDAT");
        // M*/ twice: 12/100 of the balance, then days/300 of that, each
        // truncated toward zero.
        const int64_t yearly = Balance() * 12 / 100;
        const int64_t interest = yearly * days / 300;
        if (interest == 0)
            return;
        Add(interest);
        Transact(kInterest);
        SetGameVariable("PORTDAT", GameVariable("STARDATE"));
    }

    std::vector<Entry> Transactions()
    {
        std::vector<Entry> entries;
        const Starflight::DataArchive& data = g_world.data;
        const int transText = ClassIdByName("BANK-TRANS");
        for (int offset : ChildOffsets(FindInstanceOfClass("BANK")))
        {
            const Starflight::InstanceNode& node = data.Instances()[static_cast<size_t>(data.InstanceIndex(offset))];
            const uint8_t* bytes = data.InstanceBytes(node);
            if (!bytes)
                continue;
            Entry entry;
            entry.kind = node.species;
            entry.amount = ReadDouble(bytes + kAmount);
            entry.date = ReadWord(bytes + kDate);
            if (const uint8_t* record = data.RecordBytes(transText, node.species))
                entry.text.assign(reinterpret_cast<const char*>(record + 1), std::min<int>(record[0], 18));
            entries.push_back(entry);
        }
        return entries;
    }
}
