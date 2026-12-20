import jdk.vm.ci.meta.*;
import jdk.vm.ci.runtime.*;
import jdk.vm.ci.code.*;
import jdk.vm.ci.services.*;

public class Main {
    public static void main(String[] args) {
        System.out.println("kind=" + JavaKind.Int + ":" + JavaKind.Int.getSlotCount()
            + ":" + JavaKind.Long.needsTwoSlots() + ":" + JavaKind.Int.getTypeChar());
        System.out.println("const=" + JavaConstant.INT_1.asInt() + ":" + JavaConstant.TRUE.asBoolean()
            + ":" + JavaConstant.NULL_POINTER.isNull());
        System.out.println("factory=" + JavaConstant.forLong(5).asLong()
            + ":" + JavaConstant.FALSE.isDefaultForKind());
        try {
            JVMCI.initialize();
            JVMCI.getRuntime();
            System.out.println("rt=enabled");
        } catch (InternalError e) {
            System.out.println("rt=disabled:" + e.getMessage());
        }
        System.out.println("prop=" + (Services.getSavedProperty("java.version", "") != null));
        System.out.println("empty=" + new Assumptions().isEmpty());
        InstalledCode code = new InstalledCode("probe");
        System.out.println("code=" + code.getName() + ":" + code.isValid());
        Register.RegisterCategory cpu = new Register.RegisterCategory("CPU");
        Register r = new Register(1, 2, "rax", cpu);
        System.out.println("reg=" + r.toString() + ":" + r.encoding() + ":" + cpu.toString());
        System.out.println("enum=" + TriState.TRUE.isTrue() + ":" + DeoptimizationReason.None);
    }
}
