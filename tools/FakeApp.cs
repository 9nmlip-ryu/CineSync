using System;
using System.Threading;
// Stands in for the client in tests: 1.3.0 starts but never says that it is ready.
internal static class FakeApp {
    static int Main(string[] args){
        if(args.Length==1&&args[0]=="--stay"){Thread.Sleep(60000);return 0;}
        if(args.Length!=2||args[0]!="--upgrade-start"||Build.Version=="1.3.0")return 5;
        using(var signal=EventWaitHandle.OpenExisting(@"Local\CineSync-Ready-"+args[1]))signal.Set();
        Thread.Sleep(1500);return 0;
    }
}
