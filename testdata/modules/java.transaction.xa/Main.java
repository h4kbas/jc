import javax.transaction.xa.*;
public class MainXa {
    static final class TestXid implements Xid {
        final int format;
        final byte[] gtrid;
        final byte[] bqual;
        TestXid(int format, byte[] gtrid, byte[] bqual) {
            this.format = format;
            this.gtrid = gtrid;
            this.bqual = bqual;
        }
        public int getFormatId() { return format; }
        public byte[] getGlobalTransactionId() { return gtrid; }
        public byte[] getBranchQualifier() { return bqual; }
    }
    static final class TestResource implements XAResource {
        int timeout;
        Xid current;
        boolean prepared;
        public void start(Xid xid, int flags) throws XAException {
            if (flags != TMNOFLAGS) throw new XAException(XAException.XAER_INVAL);
            if (current != null) throw new XAException(XAException.XAER_PROTO);
            current = xid;
            System.out.println("start=" + flags);
        }
        public void end(Xid xid, int flags) throws XAException {
            if (current != xid) throw new XAException(XAException.XAER_NOTA);
            System.out.println("end=" + flags);
        }
        public int prepare(Xid xid) throws XAException {
            if (current != xid) throw new XAException(XAException.XAER_NOTA);
            prepared = true;
            return XA_OK;
        }
        public void commit(Xid xid, boolean onePhase) throws XAException {
            if (current != xid) throw new XAException(XAException.XAER_NOTA);
            System.out.println("commit=" + onePhase + ":" + prepared);
            current = null;
            prepared = false;
        }
        public void rollback(Xid xid) throws XAException {
            if (current != xid) throw new XAException(XAException.XAER_NOTA);
            System.out.println("rollback");
            current = null;
        }
        public void forget(Xid xid) throws XAException {}
        public Xid[] recover(int flag) throws XAException {
            if (flag == TMSTARTRSCAN) return current == null ? new Xid[0] : new Xid[]{current};
            return new Xid[0];
        }
        public boolean isSameRM(XAResource other) { return this == other; }
        public int getTransactionTimeout() { return timeout; }
        public boolean setTransactionTimeout(int seconds) { timeout = seconds; return true; }
    }
    public static void main(String[] args) throws Exception {
        TestXid xid = new TestXid(7, new byte[]{1, 2}, new byte[]{3});
        TestResource r = new TestResource();
        System.out.println("xid=" + xid.getFormatId() + ":" + xid.getGlobalTransactionId().length
            + ":" + xid.getBranchQualifier().length + ":" + Xid.MAXGTRIDSIZE + ":" + Xid.MAXBQUALSIZE);
        System.out.println("timeout=" + r.setTransactionTimeout(30) + ":" + r.getTransactionTimeout()
            + ":" + r.isSameRM(r) + ":" + r.isSameRM(new TestResource()));
        r.start(xid, XAResource.TMNOFLAGS);
        r.end(xid, XAResource.TMSUCCESS);
        System.out.println("recover=" + r.recover(XAResource.TMSTARTRSCAN).length + ":"
            + r.recover(XAResource.TMENDRSCAN).length);
        System.out.println("prepare=" + r.prepare(xid));
        r.commit(xid, false);
        try {
            r.start(xid, XAResource.TMJOIN);
        } catch (XAException e) {
            System.out.println("badjoin=" + e.errorCode + ":" + e.getMessage());
        }
        try {
            r.commit(xid, true);
        } catch (XAException e) {
            System.out.println("nota=" + e.errorCode + ":" + e.getMessage());
        }
        XAException e0 = new XAException();
        XAException e1 = new XAException("boom");
        XAException e2 = new XAException(XAException.XAER_RMERR);
        System.out.println("exc=" + e0.errorCode + ":" + e0.getMessage() + ":" + e1.errorCode + ":"
            + e1.getMessage() + ":" + e2.errorCode + ":" + e2.errorCode);
        System.out.println("consts=" + XAException.XA_RBROLLBACK + ":" + XAException.XA_RBEND + ":"
            + XAException.XA_HEURCOM + ":" + XAResource.TMSTARTRSCAN + ":" + XAResource.TMONEPHASE);
    }
}
