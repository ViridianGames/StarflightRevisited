#ifndef _BANK_H_
#define _BANK_H_

#include <cstdint>
#include <string>
#include <vector>

// The player's Interstel account, as the original's BANK-OV keeps it: the
// BANK instance in the object tree holds the last booked balance
// (MASTERBALANCE), the working balance that purchases and fines change
// (BALANCE) and a flag saying the two differ (TFLAG). A transaction books
// the difference as a BANK-TRANS child (the last nine are kept), with its
// kind (a BANK-TRANS record: FINE, SHIP CONFIGURATION ...) and stardate.
// Everything works on g_world.
namespace Bank
{
    // Transaction kinds: the BANK-TRANS record numbers.
    enum Kind
    {
        kFine = 0,
        kShipConfiguration = 1,
        kTradeDepot = 2,
        kBonus = 3,
        kPersonnel = 4,
        kInterest = 5,
        kGamePurchase = 6,
    };

    int64_t Balance();        // D@BALANCE
    int64_t BookedBalance();  // MASTERBALANCE
    void SetBalance(int64_t); // D!BALANCE
    // ?BALANCE: the working balance covers 'amount'.
    bool CanAfford(int64_t amount);
    // INIT-BALANCE: start a purchase from the booked balance.
    void InitBalance();
    // T+BALANCE: add (or, negative, take) an amount and mark it for booking.
    void Add(int64_t amount);
    // TRANSACT: book the change since the last booking as one transaction.
    void Transact(int kind);
    // The original's (INIT-BALANCE, T+BALANCE, TRANSACT) in one call.
    void Charge(int64_t amount, int kind);
    // INT%: 12% a year on the balance since the last time (PORTDAT).
    void Interest();

    struct Entry
    {
        int kind = 0;
        int date = 0;
        int64_t amount = 0; // as stored: positive is money out
        std::string text;
    };
    std::vector<Entry> Transactions();
}

#endif
