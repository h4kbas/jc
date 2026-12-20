import jdk.dynalink.*;
import jdk.dynalink.linker.*;
import jdk.dynalink.support.*;
import jdk.dynalink.linker.support.TypeUtilities;
import java.lang.invoke.*;
import java.util.Arrays;

public class Main {
    static class Linker implements GuardingDynamicLinker {
        int calls;
        public GuardedInvocation getGuardedInvocation(LinkRequest req, LinkerServices ls) {
            calls++;
            return new GuardedInvocation(MethodHandles.dropArguments(
                MethodHandles.constant(String.class, "linked:" + req.getArguments().length),
                0, req.getCallSiteDescriptor().getMethodType().parameterArray()));
        }
    }
    public static void main(String[] args) throws Throwable {
        Operation op = StandardOperation.GET.withNamespace(StandardNamespace.PROPERTY).named("foo");
        System.out.println("op=" + op + " base=" + NamedOperation.getBaseOperation(op)
            + " name=" + NamedOperation.getName(op) + " first=" + StandardNamespace.findFirst(op));
        NamespaceOperation no = new NamespaceOperation(StandardOperation.CALL, StandardNamespace.METHOD, StandardNamespace.PROPERTY);
        NamedOperation n = new NamedOperation(no, "bar");
        System.out.println("no=" + no + " n=" + n + " same=" + n.equals(new NamedOperation(
            new NamespaceOperation(StandardOperation.CALL, StandardNamespace.METHOD, StandardNamespace.PROPERTY), "bar")));
        System.out.println("ops=" + Arrays.toString(StandardOperation.values())
            + " ns=" + Arrays.toString(StandardNamespace.values()));
        MethodHandles.Lookup lk = MethodHandles.lookup();
        CallSiteDescriptor d = new CallSiteDescriptor(lk, op,
            MethodType.methodType(Object.class, Object.class, String.class));
        System.out.println("desc=" + d + " mt=" + d.getMethodType() + " lookup=" + (d.getLookup() == lk));
        CallSiteDescriptor d2 = d.changeMethodType(MethodType.methodType(Object.class, Object.class));
        System.out.println("changed=" + d2 + " eq=" + d.equals(d2) + " opEq=" + d.getOperation().equals(op));
        Linker linker = new Linker();
        DynamicLinkerFactory f = new DynamicLinkerFactory();
        f.setPrioritizedLinker(linker);
        DynamicLinker dl = f.createLinker();
        LinkerServices ls = dl.getLinkerServices();
        System.out.println("dl=" + (dl != null) + " ls=" + (ls != null)
            + " conv=" + ls.canConvert(String.class, Object.class) + "," + ls.canConvert(Object.class, String.class)
            + "," + ls.compareConversion(String.class, String.class, Object.class));
        CallSiteDescriptor siteDesc = new CallSiteDescriptor(lk, StandardOperation.GET.named("foo"),
            MethodType.methodType(String.class, Object.class));
        SimpleRelinkableCallSite site = new SimpleRelinkableCallSite(siteDesc);
        dl.link(site);
        System.out.println("linked=" + site.dynamicInvoker().invoke("recv") + ":" + linker.calls);
        ChainedCallSite chain = new ChainedCallSite(siteDesc);
        dl.link(chain);
        System.out.println("chain=" + chain.dynamicInvoker().invoke("x"));
        System.out.println("types=" + TypeUtilities.isSubtype(String.class, Object.class) + ","
            + TypeUtilities.isWrapperType(Integer.class) + "," + TypeUtilities.getPrimitiveType(Integer.class).getName());
        SwitchPoint sp = new SwitchPoint();
        System.out.println("sp=" + sp.hasBeenInvalidated());
        SwitchPoint.invalidateAll(new SwitchPoint[] { sp });
        System.out.println("sp2=" + sp.hasBeenInvalidated());
    }
}
