"""Offline individual-copy ledger. Times are absolute world minutes."""
from dataclasses import dataclass, field
from composer import check


@dataclass
class Ledger:
    capacity: int = 3
    balance: int = 0
    copies: dict = field(default_factory=dict)
    receipts: dict = field(default_factory=dict)

    def stock(self, serial, game, owner):
        check(serial and serial not in self.copies and game and owner,"Invalid copy")
        self.copies[serial] = dict(game=game,owner=owner,holder=owner)

    def expire(self, now):
        for item in self.copies.values():
            if "reserve" in item and item["reserve"]["until"]<=now:
                del item["reserve"]

    def reserve(self, serial, player, mission, now, duration):
        self.expire(now)
        item = self.copies[serial]
        check(player and mission and duration>0 and "reserve" not in item and
              item["holder"]==item["owner"] and not item.get("missing"),"Copy unavailable")
        item["reserve"] = dict(player=player,mission=mission,until=now+duration)

    def cancel(self, mission):
        for item in self.copies.values():
            if item.get("reserve",{}).get("mission")==mission:
                del item["reserve"]

    def rent(self, serial, player, mission, now, days, price, receipt):
        self.expire(now)
        request = [serial,player,mission,days,price]
        if receipt in self.receipts:
            check(self.receipts[receipt]==request,"Receipt reused for another delivery")
            return False
        item = self.copies[serial]
        ticket = item.get("reserve",{})
        check(ticket.get("player")==player and ticket.get("mission")==mission and
              not item.get("missing"),"Missing reservation")
        check(receipt and 0<=price<=self.balance and days>0,"Invalid fee or duration")
        check(sum(i["holder"]==player and "due" in i for i in self.copies.values())<self.capacity,"Bag full")
        self.balance-=price
        del item["reserve"]
        item.update(holder=player,due=now+days*1440)
        self.receipts[receipt]=request
        return True

    def give_back(self,serial,player,owner):
        item=self.copies[serial]
        check(item["holder"]==player and item["owner"]==owner and "due" in item,"Wrong return")
        item["holder"]=owner
        del item["due"]

    def reconcile(self, catalog):
        for item in self.copies.values():
            item["missing"]=item["game"] not in catalog
            if item["missing"]:
                item.pop("reserve",None)
        return sorted(k for k,v in self.copies.items() if v["missing"])
