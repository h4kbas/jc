package reactor.blockhound.integration;
import reactor.blockhound.BlockHound;
public interface BlockHoundIntegration {
  void applyTo(BlockHound.Builder builder);
}
