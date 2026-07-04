import urllib.request
import urllib.parse
import json
import os
import time

def download_mahjong_png(filename, width=960):
    api_url = "https://en.wikipedia.org/w/api.php?"
    params = {
        "action": "query",
        "format": "json",
        "prop": "imageinfo",
        "titles": f"File:{filename}",
        "iiprop": "url",
        "iiurlwidth": width
    }
    
    # Using a more descriptive User-Agent as requested by Wikimedia policy
    headers = {
        'User-Agent': 'MahjongAssetBot/1.0 (https://yuleshow.com; contact: yuleshow@gmail.com)'
    }

    try:
        url_with_params = api_url + urllib.parse.urlencode(params)
        req = urllib.request.Request(url_with_params, headers=headers)
        
        with urllib.request.urlopen(req) as response:
            data = json.loads(response.read().decode())
            
        pages = data.get("query", {}).get("pages", {})
        for page_id in pages:
            image_info = pages[page_id].get("imageinfo", [])
            if image_info:
                png_url = image_info[0]["thumburl"]
                output_name = filename.replace(".svg", ".png")
                
                # Check if file already exists to avoid redundant downloads
                if os.path.exists(output_name):
                    print(f"Skipping {output_name} (already exists)")
                    return

                print(f"Downloading {output_name}...")
                file_req = urllib.request.Request(png_url, headers=headers)
                with urllib.request.urlopen(file_req) as file_resp:
                    with open(output_name, 'wb') as f:
                        f.write(file_resp.read())
                
                # Sleep for 1 second between successful downloads to be polite
                time.sleep(1)
            else:
                print(f"Error: No info for {filename}")
    except Exception as e:
        print(f"Failed {filename}: {e}")
        # If we hit a rate limit, wait longer before trying the next one
        if "429" in str(e):
            print("Rate limit hit. Cooling down for 5 seconds...")
            time.sleep(5)

# FULL SET
tiles = [
    *[f"MJt{i}-.svg" for i in range(1, 10)], # Dots
    *[f"MJs{i}-.svg" for i in range(1, 10)], # Bamboo
    *[f"MJw{i}-.svg" for i in range(1, 10)], # Characters
    "MJf1-.svg", "MJf2-.svg", "MJf3-.svg", "MJf4-.svg", # Winds
    "MJd1-.svg", "MJd2-.svg", "MJd3-.svg" # Dragons
]

if __name__ == "__main__":
    for tile in tiles:
        download_mahjong_png(tile)
    print("\nAll downloads complete.")
