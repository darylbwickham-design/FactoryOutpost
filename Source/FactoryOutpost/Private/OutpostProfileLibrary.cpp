#include "OutpostProfileLibrary.h"

UOutpostProfile* UOutpostProfileLibrary::MakeVanillaProfile(UObject* Outer)
{
    return NewObject<UOutpostProfile>(Outer ? Outer : GetTransientPackage());
}

