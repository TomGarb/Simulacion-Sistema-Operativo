import subprocess
import time
import sys

# Lines to send
lines = [
    "AAAABBBBCCCCDDDD",
    "1111222233334444",
    "XXXXYYYYZZZZWWWW",
    "MMMMNNNNOOOOPPPP",
    "QQQQRRRRSSSSTTTT",
    "UUUUVVVVWWWWXXXX",
    "YYYYZZZZ00001111",
    "2222333344445555"
]

print("Starting interaction script with history capture...", flush=True)

sent_count = 0

# Give tmux some time to start the panes
time.sleep(2)

while sent_count < len(lines):
    # Capture pane output with scrollback history (-S -)
    try:
        res = subprocess.run(
            ["tmux", "capture-pane", "-S", "-", "-p", "-t", "pmp_test:9"],
            capture_output=True,
            text=True,
            check=True
        )
        output = res.stdout
    except subprocess.CalledProcessError as e:
        print(f"Error capturing pane: {e}", flush=True)
        time.sleep(1)
        continue

    # Count how many prompts are in the entire history
    prompts = output.count("Ingrese")
    
    if prompts > sent_count:
        next_line = lines[sent_count]
        print(f"Detected prompt #{prompts} (total in history). Sending line #{sent_count+1}: {next_line}", flush=True)
        # Send keys
        subprocess.run(
            ["tmux", "send-keys", "-t", "pmp_test:9", next_line, "Enter"],
            check=True
        )
        sent_count += 1
    
    time.sleep(0.5)

print("All lines successfully sent!", flush=True)
