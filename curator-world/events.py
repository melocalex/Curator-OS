"""Deterministic virtual-time simulation for authoring and replaying NPC routines."""
import heapq
from dataclasses import asdict
from composer import check
from inventory import Ledger

SIGNATURES = {
    "stock": (str,str,str), "reserve": (str,str,str,int), "rent": (str,str,str,int,int,str),
    "give_back": (str,str,str), "cancel": (str,), "meet": (str,str), "seat": (str,str,int),
    "arrive": (str,str), "visit": (str,), "leave": (str,), "weather": (str,),
    "activity": (str,int), "note": (str,), "reconcile": (list,)
}


class Simulation:
    LIMIT = 128

    def __init__(self,seed=1,capacity=3,balance=0,holidays=(),groups=None):
        self.ledger=Ledger(capacity,balance)
        self.queue=[]
        self.history=[]
        self.pending=set()
        self.completed=set()
        self.origin=None
        self.seed=seed
        self.now=self.sequence=0
        self.holidays=list(holidays)
        self.groups=groups or {}
        self.visits={}
        self.seats={}
        self.arrivals={}
        self.friends={}
        self.minutes={}
        self.triggers={}
        self.weather="dry"
        self.external=False

    def working(self, day):
        return day not in self.holidays and (day+5)%7<5

    def next_morning(self, hour=8):
        check(0<=hour<24,"Invalid morning")
        return (self.now//1440+1)*1440+hour*60

    def forecast(self,day):
        return ((self.seed ^ (day*2654435761)) & 0xffffffff)%4

    def schedule(self, key, at, kind, args, source="world", every=0, room=None):
        check(kind in SIGNATURES and len(args)==len(SIGNATURES[kind]) and
              all(type(v) is t for v,t in zip(args,SIGNATURES[kind])),f"Invalid event {kind}")
        check(type(at) is int and at>=self.now and type(every) is int and every>=0 and
              type(key) is str and key and type(source) is str and len(key)<=128,"Invalid schedule")
        check(self.origin!=(kind,args),"Recursive event")
        if key in self.pending or key in self.completed:
            return False
        check(len(self.queue)<self.LIMIT and len(str(args))<=512,"Event budget exceeded")
        self.sequence+=1
        heapq.heappush(self.queue,(at,self.sequence,key,kind,args,source,every,room))
        self.pending.add(key)
        return True

    def shift(self,minutes):
        check(type(minutes) is int and self.now+minutes>=0,"Invalid shift")
        self.now+=minutes
        self.queue=[(row[0]+minutes,*row[1:]) for row in self.queue]
        for item in self.ledger.copies.values():
            if "due" in item: item["due"]+=minutes
            if "reserve" in item: item["reserve"]["until"]+=minutes
        for seat in self.seats.values(): seat["until"]+=minutes

    def _expire(self):
        self.ledger.expire(self.now)
        self.seats={k:v for k,v in self.seats.items() if v["until"]>self.now}

    def _apply(self,kind,a):
        if kind=="reserve":
            self.ledger.reserve(*a[:3],self.now,a[3])
        elif kind=="rent":
            self.ledger.rent(*a[:3],self.now,*a[3:])
        elif kind in ("stock","give_back","cancel","reconcile"):
            getattr(self.ledger,kind)(*a)
        elif kind=="meet":
            who,where=a
            self.friends[who]=dict(last=where,visits=1+self.friends.get(who,{}).get("visits",0))
        elif kind=="seat":
            seat,who,ttl=a
            check(ttl>0 and seat not in self.seats,"Occupied seat")
            self.seats[seat]=dict(who=who,until=self.now+ttl)
        elif kind=="arrive":
            group,who=a
            check(who in self.groups[group],"Unknown group member")
            team=self.arrivals.setdefault(group,[])
            if who not in team:
                team.append(who)
                if set(team)==set(self.groups[group]):
                    self.schedule("ready_"+group,self.now,"note",[group],"barrier")
        elif kind=="activity":
            check(a[1]>=0,"Invalid duration")
            self.minutes[a[0]]=self.minutes.get(a[0],0)+a[1]
        elif kind=="weather":
            check(a[0] in ("dry","rain"),"Bad weather")
            if a[0]==self.weather: return
            self.weather=a[0]
        elif kind=="visit":
            room=a[0]
            self.visits[room]=self.visits.get(room,0)+1
            if room in self.triggers and self.visits[room]==self.triggers[room]["count"]:
                self.schedule(**self.triggers[room]["event"],at=self.now)
        elif kind=="leave":
            self.queue=[row for row in self.queue if row[7]!=a[0]]
            heapq.heapify(self.queue)
            self.pending={row[2] for row in self.queue}

    def advance(self,minutes):
        check(type(minutes) is int and minutes>=0,"Negative time")
        if self.external: return
        end=self.now+minutes
        while self.queue and self.queue[0][0]<=end:
            row=heapq.heappop(self.queue)
            at,seq,key,kind,args,source,every,room=row
            self.now=at
            self._expire()
            self.pending.remove(key)
            self.origin=(kind,args)
            try:
                self._apply(kind,args)
            finally:
                self.origin=None
            self.history.append(dict(at=at,id=key,kind=kind,args=args,source=source))
            self.completed.add(key)
            if every:
                # Coalesce missed callbacks and preserve the original phase.
                nxt=at+((end-at)//every+1)*every
                self.schedule(f"{key.split('#')[0]}#{nxt}",nxt,kind,args,source,every,room)
        self.now=end
        self._expire()

    def snapshot(self):
        return {**vars(self),"ledger":asdict(self.ledger),"completed":sorted(self.completed),
                "pending":sorted(self.pending)}

    @classmethod
    def restore(cls,data):
        obj=cls()
        obj.__dict__.update(data)
        obj.ledger=Ledger(**data["ledger"])
        obj.completed=set(data["completed"])
        obj.queue=[tuple(r) for r in data["queue"] if r[2] not in obj.completed]
        heapq.heapify(obj.queue)
        obj.pending={r[2] for r in obj.queue}
        return obj


def simulate(spec):
    sim=Simulation(**spec.get("settings",{}))
    sim.triggers=spec.get("triggers",{})
    for event in spec["events"]: sim.schedule(**event)
    sim.advance(spec["minutes"])
    return sim.snapshot()
